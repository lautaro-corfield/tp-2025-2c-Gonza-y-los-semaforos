#include <memory.h>

t_memoria* inicializar_memoria(worker_resources_t *res, int tamanio_total) {
    int tamanio_pagina = res->tam_pagina;

    if (tamanio_total % tamanio_pagina != 0) {
        loggear_error(res->base.logger, "El tamaño total de memoria (%d) no es múltiplo del tamaño de página (%d).", tamanio_total, tamanio_pagina);
        return false;
    }

    t_memoria* memoria = malloc(sizeof(t_memoria));
    memoria = malloc(sizeof(t_memoria));
    memoria->tamanio_total = tamanio_total;
    memoria->tamanio_pagina = tamanio_pagina;
    memoria->cantidad_paginas = tamanio_total / tamanio_pagina;
    memoria->tabla_paginas = list_create();

    for (int i = 0; i < memoria->cantidad_paginas; i++) {
        t_pagina* pagina = malloc(sizeof(t_pagina));
        pagina->numero_pagina = i;
        pagina->data = malloc(tamanio_pagina);
        pagina->file_tag = NULL;
        pagina->modificada = false;
        pagina->en_uso = false;
        pagina->ultima_referencia = time(NULL);

        list_add(memoria->tabla_paginas, pagina);
    }

    loggear_info(
        res->base.logger, 
        "Memoria inicializada correctamente: %d bytes totales, %d bytes por página, %d páginas.",
        tamanio_total, 
        tamanio_pagina, 
        memoria->cantidad_paginas
    );

    return memoria;
}

bool cumple_file_tag(t_pagina* pagina, void* param) {
    filtro_file_tag_param* p = (filtro_file_tag_param*) param;
    if (pagina->file_tag == NULL) return false;
    return string_contains(pagina->file_tag, p->file_tag);
}

bool _modificada(t_pagina* pagina) {
    return pagina->modificada;
}

t_list* paginas_filter_param(t_list* paginas, bool (*condition)(t_pagina*, void*), void* param) {
    if (list_size(paginas) == 0) return list_create();
    t_list* result = list_create();

    for (int i = 0; i < list_size(paginas); i++) {
        t_pagina* pagina = list_get(paginas, i);
        if (condition(pagina, param)) {
            list_add(result, pagina);
        }
    }

    return result;
}

t_list* obtener_paginas_por_file_tag(t_list* tabla_paginas, char* file_tag) {
    filtro_file_tag_param param = { file_tag = file_tag };
    return paginas_filter_param(tabla_paginas, cumple_file_tag, &param);
}

t_list* obtener_paginas_modificadas(t_list* paginas) {
    return paginas_filter_param(paginas, (bool (*)(t_pagina*, void*))_modificada, NULL);
}

t_list* pedir_frames_storage(int storage_fd, t_list* numero_paginas_solicitadas){
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));

    for (int i = 0; i <= list_size(numero_paginas_solicitadas); i++) {
        buffer_add_int32(buffer, atoi(list_get(instruccion->lista_operandos, i)));
    }

    t_package* paquete = create_package(REQUIRED_FRAMES, buffer);
    send_package(storage_fd, paquete);
    destroy_package(paquete);

    t_package* paquete = recv_package(storage_fd);

    while(true){
        t_package* paquete = recv_package(storage_fd);

        if (paquete == NULL) {
            loggear_info(res->base.logger, "El Storage se ha desconectado inesperadamente.");
            break;
        }

        switch (paquete->opcode) {
            case REQUIRED_FRAMES:
                t_list* paginas = list_create();
                for (int i = 0; i <= list_size(numero_paginas_solicitadas); i++) {
                    t_pagina * nueva_pagina = malloc(sizeof(t_pagina));
                    nueva_pagina->file_tag = buffer_read_string(paquete->buffer);
                    nueva_pagina->data = buffer_read_string(paquete->buffer);
                    nueva_pagina->numero_pagina = atoi(list_get(numero_paginas_solicitadas, i));
                    nueva_pagina->en_uso = true;
                    nueva_pagina->modificada = false;
                    nueva_pagina->ultima_referencia = time(NULL);
                    list_add(paginas, nueva_pagina);
                }
                return paginas;
            default:
                return list_create();
        }
    }
}

void reemplazo_lru(){

}

void reemplazo_clock(){

}

void destruir_memoria(t_memoria* memoria) {
    if (!memoria) return;
    if (!list_is_empty(memoria->tabla_paginas)){
        list_destroy_and_destroy_elements(memoria->tabla_paginas, free);
    }
    free(memoria);
}
