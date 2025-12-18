#include <memory.h>

static int puntero_clock = 0;

t_memoria* inicializar_memoria(worker_resources_t *res, int tamanio_total) {
    int tamanio_frame = res->tam_pagina;

    if (tamanio_total % tamanio_frame != 0) {
        loggear_error(res->base.logger, "El tamaño total de memoria (%d) no es múltiplo del tamaño de frame (%d).", tamanio_total, tamanio_frame);
        return NULL;
    }

    t_memoria* memoria = malloc(sizeof(t_memoria));
    memoria->tamanio_total = tamanio_total;
    memoria->memoria_interna = malloc(tamanio_total);
    memoria->tamanio_frame = tamanio_frame;
    memoria->cantidad_frames = tamanio_total / tamanio_frame;
    memoria->tabla_frames = list_create();

    for (int i = 0; i < memoria->cantidad_frames; i++) {
        t_frame* frame = malloc(sizeof(t_frame));
        frame->data = memoria->memoria_interna + (i * tamanio_frame);
        loggear_info(res->base.logger, "Base frame %d : %p", i , frame->data);
        frame->numero_pagina = -1;
        frame->numero_frame = i;
        frame->file_tag = NULL;
        frame->tamanio_frame = tamanio_frame;
        frame->modificada = false;
        frame->en_uso = false;
        frame->ultima_referencia = now_ns();

        list_add(memoria->tabla_frames, frame);
    }

    loggear_info(
        res->base.logger, 
        "Memoria inicializada correctamente: %d bytes totales, %d bytes por frame, %d frames, en direccion %p",
        tamanio_total, 
        tamanio_frame, 
        memoria->cantidad_frames,
        memoria->memoria_interna
    );

    return memoria;
}

bool cumple_file_tag(t_frame* pagina, void* param) {
    filtro_file_tag_param* p = (filtro_file_tag_param*) param;
    if (pagina->file_tag == NULL) return false;
    return strcmp(pagina->file_tag, p->file_tag) == 0;
}

bool _modificada(t_frame* pagina) {
    return pagina->modificada;
}

t_list* paginas_filter_param(t_list* paginas, bool (*condition)(t_frame*, void*), void* param) {
    if (list_size(paginas) == 0) return list_create();
    t_list* result = list_create();

    for (int i = 0; i < list_size(paginas); i++) {
        t_frame* pagina = list_get(paginas, i);
        if (condition(pagina, param)) {
            list_add(result, pagina);
        }
    }

    return result;
}

t_frame* obtener_pagina_por_file_tag_y_numero(char* file_tag, int numero_pagina) {
    
    t_list* paginas_file = obtener_paginas_por_file_tag(MEMORIA_INTERNA->tabla_frames, file_tag);
    
    bool cumple_numero_pagina(void* arg){
        t_frame* pagina = (t_frame*) arg;
        return pagina->numero_pagina == numero_pagina;
    };

    t_frame* frame = list_find(paginas_file, cumple_numero_pagina);
    list_destroy(paginas_file);
    return frame;
}

t_list* obtener_paginas_por_file_tag(t_list* tabla_frames, char* file_tag) {
    filtro_file_tag_param param = { file_tag = file_tag };
    return paginas_filter_param(tabla_frames, cumple_file_tag, &param);
}

t_list* obtener_paginas_modificadas(t_list* paginas) {
    return paginas_filter_param(paginas, (bool (*)(t_frame*, void*))_modificada, NULL);
}

bool pedir_frames_storage(worker_resources_t* res, char* file_tag, int numero_pagina_solicitada){
    t_frame* frame_victima = ejecutar_algoritmo_desalojo(res);

    if (frame_victima == NULL){
        loggear_error(res->base.logger, "Error al obtener frame");
        return false;
    }

    if (frame_victima->modificada) {
        bool resultado = enviar_pagina_storage(res, frame_victima);
        if (!resultado) return false;
    }

    loggear_info(
        res->base.logger, 
        "## Query %d: - Memoria Miss - File: %s - Pagina: %d",
        res->ejecutando_qc_id,
        file_tag,
        numero_pagina_solicitada
    );

    t_buffer* buffer = buffer_create(0);
    buffer_add_int32(buffer, res->ejecutando_qc_id);
    buffer_add_string(buffer, file_tag);
    buffer_add_int32(buffer, numero_pagina_solicitada);

    t_package* paquete_enviar = create_package(READ, buffer);
    send_package(res->storage_fd, paquete_enviar);
    destroy_package(paquete_enviar);

    t_package* paquete = recv_package(res->storage_fd);

    if (paquete == NULL) {
        return false;
    }

    switch (paquete->opcode) {
        case OP_OK:
            if (frame_victima->modificada && frame_victima->numero_pagina != -1){
                loggear_info(
                    res->base.logger, 
                    "## Query %d: Se reemplaza la página %s/%d por la %s/%d",
                    res->ejecutando_qc_id,
                    frame_victima->file_tag,
                    frame_victima->numero_pagina,
                    file_tag,
                    numero_pagina_solicitada
                );
            }

            //ASIGNAR MARCO
            loggear_info(
                res->base.logger, 
                "## Query %d: Se asigna marco %d a la página %d perteneciente al FILE:TAG %s",
                res->ejecutando_qc_id,
                frame_victima->numero_frame,
                numero_pagina_solicitada,
                file_tag
            );
            frame_victima->numero_pagina = numero_pagina_solicitada;
            if (frame_victima->file_tag != NULL) {
                free(frame_victima->file_tag);
            }
            frame_victima->file_tag = strdup(file_tag); // Duplicamos el file_tag para que el frame tenga su propia copia
            frame_victima->modificada = false;
            frame_victima->en_uso = true;
            frame_victima->ultima_referencia = now_ns();

            buffer_read(paquete->buffer, frame_victima->data, frame_victima->tamanio_frame);

            loggear_info(
                res->base.logger, 
                "## Query %d: - Memoria Add - File: %s - Pagina: %d - Marco %d",
                res->ejecutando_qc_id,
                file_tag,
                numero_pagina_solicitada,
                frame_victima->numero_frame
            );
            destroy_package(paquete);
            return true;
        case OP_ERROR:
            destroy_package(paquete);
            return false;
        default:
            destroy_package(paquete);
            return false;
    }
    return false;
}

bool enviar_pagina_storage(worker_resources_t* res, t_frame* pagina){
    if (pagina->file_tag == NULL){
        loggear_error(res->base.logger, "Error al enviar página al storage. La página no tiene file_tag.");
        return false;
    }

    t_buffer* buffer = buffer_create(0);
    buffer_add_int32(buffer, res->ejecutando_qc_id);
    buffer_add_string(buffer, pagina->file_tag);
    buffer_add_int32(buffer, pagina->numero_pagina);
    buffer_add(buffer, pagina->data, pagina->tamanio_frame);
    t_package* paquete = create_package(WRITE, buffer);
    send_package(res->storage_fd, paquete);
    destroy_package(paquete);

    bool resultado = escuchar_storage(res, NULL);

    if (resultado){
        loggear_info(
            res->base.logger, 
            "## Query %d: Se libera el Marco %d a la página %d perteneciente al FILE:TAG %s",
            res->ejecutando_qc_id,
            pagina->numero_frame,
            pagina->numero_pagina,
            pagina->file_tag
        );
    }

    return resultado;
}

t_frame* ejecutar_algoritmo_desalojo(worker_resources_t* res){
    char * algoritmo = config_get_string_value(res->base.config, KEY_ALGORITMO_REEMPLAZO);

    if (strcmp(algoritmo, "LRU") == 0){
        return reemplazo_lru();
    }
    if (strcmp(algoritmo, "CLOCK-M") == 0){
        return reemplazo_clock_modificado();
    }
    loggear_error(res->base.logger, "Algoritmo de desalojo no reconocido.");
    return NULL;
}

t_list* obtener_list_frames(){
    bool _ordenar_por_numero_frame(void* a, void* b) {
	    t_frame* frame_a = (t_frame*) a;
	    t_frame* frame_b = (t_frame*) b;
	    return frame_a->numero_frame < frame_b->numero_frame ? true : false;
	};
    
    return list_sorted(MEMORIA_INTERNA->tabla_frames, _ordenar_por_numero_frame);
}

t_frame* reemplazo_lru(){
    void* min_ultima_referencia(void* a, void* b) {
	    t_frame* frame_a = (t_frame*) a;
	    t_frame* frame_b = (t_frame*) b;
	    return frame_a->ultima_referencia < frame_b->ultima_referencia ? frame_a : frame_b;
	};

    t_list* tabla_frames = obtener_list_frames();;

    t_frame* frame = list_get_minimum(tabla_frames, min_ultima_referencia);
    list_destroy(tabla_frames);
    return frame;
}

t_frame* reemplazo_clock_modificado() {   
    t_list* tabla_frames = obtener_list_frames();
    int total_frames = list_size(tabla_frames);
    
    while(true) {
        for (int i = 0; i < total_frames; i++) {
            int index = (puntero_clock + i) % total_frames;
            t_frame* frame = list_get(tabla_frames, index);
            if (!frame->en_uso && !frame->modificada) {
                puntero_clock = (index + 1) % total_frames;
                printf("Ultimo puntero %d", puntero_clock);
                return frame;
            }
        }

        for (int i = 0; i < total_frames; i++) {
            int index = (puntero_clock + i) % total_frames;
            t_frame* frame = list_get(tabla_frames, index);
            
            if (!frame->en_uso && frame->modificada) {
                puntero_clock = (index + 1) % total_frames;
                printf("Ultimo puntero %d", puntero_clock);
                return frame;
            }
            frame->en_uso = false;
        }
    }
}

void frame_destroy(void* data) {
    t_frame* frame = (t_frame*)data;
    if (frame->file_tag != NULL) {
        free(frame->file_tag);
    }
    free(frame);
}

void destruir_memoria(t_memoria* memoria) {
    if (!memoria) return;
    if (!list_is_empty(memoria->tabla_frames)){
        list_destroy_and_destroy_elements(memoria->tabla_frames, frame_destroy);
    }
    free(memoria->memoria_interna);
    free(memoria);
}

//Bloqueo por I/O.
bool escuchar_storage(worker_resources_t * res, char * informacion){
    t_package* paquete = recv_package(res->storage_fd);

    if (paquete == NULL) {
        loggear_info(res->base.logger, "El Storage se ha desconectado inesperadamente.");
        return false;
    }

    switch (paquete->opcode) {
        case OP_OK:
            destroy_package(paquete);
            return true;
        case OP_ERROR:
            loggear_error(res->base.logger, "Error al ejecutar instrucción.");
            destroy_package(paquete);
            return false;
        default:
            loggear_warning(res->base.logger, "Petición desconocida recibida del storage.");
            destroy_package(paquete);
            return false;
    }

    return false;
}

long long now_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);

    return (long long)ts.tv_sec * 1000000000LL +
           (long long)ts.tv_nsec;
}
