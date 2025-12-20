#include <main.h>
#include <signal.h>
// --- Main ---

t_memoria* MEMORIA_INTERNA = NULL;
int retardo_memoria_segundos = 0;
worker_resources_t resources = {0};
interruption_args_t int_args = {0};
pthread_t hilo_interrupter;
bool seguir_ejecutando_interrupciones = true;

void signal_handler(int signum) {
    if (signum == SIGINT && seguir_ejecutando_interrupciones) {
        loggear_info(resources.base.logger, "Señal SIGINT recibida. Liberando recursos...");
        liberar_recursos(&resources);
        exit(0);
    }
}

int main(int argc, char* argv[]) {

    if (!inicializar(&resources, argc, argv)) {
        liberar_recursos(&resources);
        abort();
    }

    signal(SIGINT, signal_handler);

    if (!conectar_a_servidores(&resources)) {
        liberar_recursos(&resources);
        abort();
    }

    int tam_memoria_total = config_get_int_value(resources.base.config, KEY_TAM_MEMORIA);
    
    MEMORIA_INTERNA = inicializar_memoria(&resources, tam_memoria_total);

    if (MEMORIA_INTERNA == NULL){
        liberar_recursos(&resources);
        abort();
    }

    loggear_info(resources.base.logger, "Worker listo para recibir queries.");

    retardo_memoria_segundos = config_get_int_value(resources.base.config, KEY_RETARDO_MEMORIA) * 1000;

    bool ejecutando = true;

    //Creamos un hilo especifico para escuchar interrupciones.
    bool interrupcion_flag = false;
    char* motivo_interrupcion = NULL;


    int_args.fd = resources.interrupter_fd;
    int_args.interruption_flag = &interrupcion_flag;
    int_args.motivo = &motivo_interrupcion;
    int_args.ejecutar = &seguir_ejecutando_interrupciones;

    pthread_create(&hilo_interrupter, NULL, (void*) set_interruption, &int_args);
    // No hacemos detach para poder hacer join luego

	while (true){
		qc_t* qc = recibir_query(resources.master_fd, resources.base); //Se queda en espera a que le asignen un QC
        resources.ejecutando_qc_id = qc->id;
		do {
			//Logica de ejecucion de QC
			t_instruccion* instruccion = obtener_siguiente_instruccion(qc, resources.base.logger);
			ejecutando = ejecutar_instruccion(&resources, instruccion, resources.master_fd, qc);
            if (ejecutando){
                loggear_info(resources.base.logger, "## Query %d: - Instrucción realizada: %s", qc->id, instruccion->operador);
            }

			//Logica de eschuchar interrupcion de QC
			pthread_mutex_lock(&resources.mutex_interrupcion);
			if (interrupcion_flag){
				interrupcion_flag = false;
				pthread_mutex_unlock(&resources.mutex_interrupcion);
                
                bool resultado = flushear_todo(&resources);

                if (!resultado){
                    loggear_error(resources.base.logger, "## Query %d: Error al flushear File:tag modificados", qc->id);
                }

                loggear_info(resources.base.logger, "## Query %d: Desalojada por pedido del Master, el motivo es: %s", qc->id, motivo_interrupcion);
				interrumpir_ejecucion(qc, resources.master_fd, resources.base.logger, motivo_interrupcion);

				ejecutando = false; // Solo para salir del do-while
			} else {
				pthread_mutex_unlock(&resources.mutex_interrupcion);
			}
			
		} while (ejecutando);
        
        if (motivo_interrupcion != NULL)
        {
            free(motivo_interrupcion);
            motivo_interrupcion = NULL;
        }
	}
    liberar_recursos(&resources);
    return EXIT_SUCCESS;
}

qc_t* recibir_query(int socket_cliente, app_resources_base_t res){
    t_package* package = recv_package(socket_cliente);

    if (package == NULL) {
        return NULL;
    }

    switch (package->opcode){
        case QUERY_REQUEST:
            qc_t* qc = inicializar_qc(package->buffer, res);
            destroy_package(package);
            loggear_info(res.logger, "## Query %d: Se recibe la Query. El path de operaciones es: %s", qc->id ,qc->path);
            return qc;  
        default:
            destroy_package(package);
            break;
    }
    
    return NULL;
}

qc_t * inicializar_qc(t_buffer* data, app_resources_base_t res){
    qc_t* qc = malloc(sizeof(qc_t));
    qc->path = buffer_read_string(data);
    qc->pc = buffer_read_int32(data);
    qc->id = buffer_read_int32(data);

    qc->instrucciones = leer_instrucciones_de_archivo(qc->path, res);

    return qc;
}

t_list* leer_instrucciones_de_archivo(char* path, app_resources_base_t res) {
    t_list* instrucciones = list_create();
    char* path_scripts = config_get_string_value(res.config, KEY_PATH_SCRIPTS);
    char* ruta_completa = string_from_format("%s/%s", path_scripts, path);

    FILE* archivo = fopen(ruta_completa, "r");
    if (!archivo) {
        free(ruta_completa);
        loggear_error(res.logger, "Error al intentar leer instrucciones desde archivo: %s", path);
        abort();
    }

    char linea[256];
    while (fgets(linea, sizeof(linea), archivo) != NULL) {
        linea[strcspn(linea, "\n")] = 0;
        if (strlen(linea) == 0) continue;

        char linea_copia[256];
        strcpy(linea_copia, linea);

        char* operador = strtok(linea_copia, " ");
        if (!operador) continue;

        char* resto = linea + strlen(operador);
        while (*resto == ' ') resto++;
        char* operandos = strdup(resto);
        // Crear lista de operandos separando por espacios
        t_list* lista_operandos = list_create();
        char* token = strtok(operandos, " ");
        while (token != NULL) {
            list_add(lista_operandos, strdup(token));
            token = strtok(NULL, " ");
        }

        t_instruccion* inst = malloc(sizeof(t_instruccion));
        inst->operador = strdup(operador);
        inst->cantidad_operandos = list_size(lista_operandos);
        inst->lista_operandos = lista_operandos;

        // Agregar a la lista de instrucciones
        list_add(instrucciones, inst);
        free(operandos);
    }
    
    fclose(archivo);
    free(ruta_completa);
    
    return instrucciones;
}

t_instruccion* obtener_siguiente_instruccion(qc_t* qc,t_logger *logger){	
	if (qc->pc >= list_size(qc->instrucciones)){
		return NULL;
	}
	
	t_instruccion* instruccion = list_get(qc->instrucciones, qc->pc);
    loggear_info(logger, "## Query %d: FETCH - Program Counter: %d - %s", qc->id, qc->pc, instruccion->operador);
	qc->pc++;
	return instruccion;
}

bool ejecutar_instruccion(worker_resources_t* res, t_instruccion* instruccion, int conexion_principal, qc_t * qc) {
    if (instruccion == NULL){
        finalizar_ejecucion(qc, res, "No hay más instrucciones para ejecutar."); 
        return false;
    }
    
    if (strcmp(instruccion->operador, "CREATE") == 0 ||
        strcmp(instruccion->operador, "TRUNCATE") == 0 ||
        strcmp(instruccion->operador, "TAG") == 0 || 
        strcmp(instruccion->operador, "DELETE") == 0 ||
        strcmp(instruccion->operador, "COMMIT") == 0
    ){
        if (strcmp(instruccion->operador, "TRUNCATE") == 0){
            int tam = atoi(list_get(instruccion->lista_operandos, 1));
            int tam_pagina = MEMORIA_INTERNA->tamanio_frame;
            if (tam % tam_pagina != 0){
                loggear_error(
                    res->base.logger, "ERROR TRUNCATE el tamaño pasado por parámetro (%d) no múltiplo del tamaño del bloque (%d).", 
                    instruccion->lista_operandos[1], 
                    MEMORIA_INTERNA->tamanio_frame
                );
                
                finalizar_ejecucion(qc, res, "Error de tamaño pasado por parametro.");
                return false;
            }
        }

        if (strcmp(instruccion->operador, "COMMIT") == 0){
            bool result = ejecutar_flush(res, instruccion);
            if (!result){
                loggear_error(res->base.logger, "ERROR al flushear en commit");
                finalizar_ejecucion(qc, res, "Error al flushear en commit.");
                return false;
            }
        }

        bool resultado = enviar_instruccion_storage(res, instruccion);
        if (!resultado)
        {
            loggear_error(res->base.logger, "ERROR al ejecutar instrucción %s en Storage", instruccion->operador);
            char* motivo = string_from_format("Error al ejecutar %s en Storage.", instruccion->operador);
            finalizar_ejecucion(qc, res, motivo);
            free(motivo);
        }
        return resultado;
        
    } else if(strcmp(instruccion->operador, "FLUSH") == 0){
        bool resultado = ejecutar_flush(res, instruccion);
        if (!resultado){
            loggear_error(res->base.logger, "ERROR al ejecutar instrucción %s en Storage", instruccion->operador);
            char* motivo = string_from_format("Error al ejecutar %s en Storage.", instruccion->operador);
            finalizar_ejecucion(qc, res, motivo);
            free(motivo);
        }
        return resultado;
    } else if (strcmp(instruccion->operador, "WRITE") == 0) {
        char* file_tag = list_get(instruccion->lista_operandos, 0);
        int base = atoi(list_get(instruccion->lista_operandos, 1));
        char* contenido = list_get(instruccion->lista_operandos, 2);


        int tamanio_frame = MEMORIA_INTERNA->tamanio_frame;
        int offset_inicial = base % tamanio_frame;
        int longitud = strlen(contenido);

        int pagina_inicial = base / tamanio_frame;
        int pagina_final = (base + longitud - 1) / tamanio_frame;

        int bytes_restantes = strlen(contenido);
        int contenido_offset = 0;

        for (int i = pagina_inicial; i <= pagina_final; i++) {

            t_frame* pagina =  obtener_pagina_por_file_tag_y_numero(file_tag, i);
            
            if (!pagina) {
                bool cargada = pedir_frames_storage(res, file_tag, i);
                if (!cargada)
                {
                    finalizar_ejecucion(qc, res, "Se pidió página al Storage y no se pudo cargar."); 
                    return false;
                } else {
                    pagina = obtener_pagina_por_file_tag_y_numero(file_tag, i);   
                }
            }
            
            int desde = (i == pagina_inicial) ? offset_inicial : 0;
            int espacio_en_pagina = tamanio_frame - desde;

            int a_copiar = (bytes_restantes < espacio_en_pagina)
                        ? bytes_restantes
                        : espacio_en_pagina;


            usleep(retardo_memoria_segundos);
            memcpy(
                pagina->data + desde,
                contenido + contenido_offset,
                a_copiar
            );

            loggear_info(
                res->base.logger, 
                "## Query %d : Acción: ESCRIBIR - Dirección Física: %d:%d - Valor: %.*s",
                qc->id,
                i,
                desde,
                a_copiar,
                contenido + contenido_offset
            );

            bytes_restantes -= a_copiar;
            contenido_offset += a_copiar;

            pagina->modificada = true;
            pagina->ultima_referencia = now_ns();
            pagina->en_uso = 1;
        }

        if (bytes_restantes != 0) {
            finalizar_ejecucion(qc, res, "No se pudo escribir todo el contenido en la memoria."); 
            return false;
        }
      
        return true;
    } else if (strcmp(instruccion->operador, "READ") == 0) {
        char* file_tag = list_get(instruccion->lista_operandos, 0);
        int base = atoi(list_get(instruccion->lista_operandos, 1));
        int size = atoi(list_get(instruccion->lista_operandos, 2));

        int tamanio_frame = MEMORIA_INTERNA->tamanio_frame;
      
        int pagina_inicial = base / tamanio_frame; // Desde el que empiezo a leer.
        int pagina_final = (base + size - 1) / tamanio_frame; // Bloque final donde termino de leer.
        int offset_inicial = base % tamanio_frame;

        char* lectura = malloc(size + 1);
        int contenido_offset = 0;
        int bytes_restantes_por_leer = size;

        for (int i = pagina_inicial; i <= pagina_final; i++){

            t_frame* pagina =  obtener_pagina_por_file_tag_y_numero(file_tag, i);
            
            if (!pagina) {
                bool cargada = pedir_frames_storage(res, file_tag, i);
                if (!cargada)
                {
                    finalizar_ejecucion(qc, res, "Se pidió página al Storage y no se pudo cargar."); 
                    return false;
                } else {
                    pagina = obtener_pagina_por_file_tag_y_numero(file_tag, i);   
                }
            }           

            int desde = (i == pagina_inicial) ? offset_inicial : 0;
            int espacio_en_pagina = tamanio_frame - desde;

            int a_copiar = (bytes_restantes_por_leer < espacio_en_pagina)
                ? bytes_restantes_por_leer
                : espacio_en_pagina;


            usleep(retardo_memoria_segundos);
            memcpy(
                lectura + contenido_offset, 
                pagina->data + desde, 
                a_copiar
            );

            contenido_offset += a_copiar;
            bytes_restantes_por_leer -= a_copiar;

            if (contenido_offset == size)
            {
                lectura[contenido_offset] = '\0';
            }
            
            loggear_info(
                res->base.logger,
                "## Query %d : Acción: LEER - Dirección Física: %d:%d - Valor: %s",
                qc->id,
                pagina->numero_pagina,
                desde,
                lectura
            );

            pagina->ultima_referencia = now_ns();
            pagina->en_uso = 1;

        }

        send_to_master(res,file_tag, lectura);
        free(lectura);
        return true;
    } else if (strcmp(instruccion->operador, "END") == 0 || instruccion->operador == NULL) {
        finalizar_ejecucion(qc, res, "Finalización normal de la Query.");
        return false;
    }

    finalizar_ejecucion(qc, res, "Se leyo una instrucción inválida."); 
    return false;
}

op_code obtener_opcode(char* operador){
    if (strcmp(operador, "CREATE") == 0) return CREATE;
    if (strcmp(operador, "TRUNCATE") == 0) return TRUNCATE;
    if (strcmp(operador, "TAG") == 0) return TAG;
    if (strcmp(operador, "DELETE") == 0) return DELETE;
    if (strcmp(operador, "COMMIT") == 0) return COMMIT;
    if (strcmp(operador, "FLUSH") == 0) return FLUSH;
    if (strcmp(operador, "WRITE") == 0) return WRITE;
    if (strcmp(operador, "READ") == 0) return READ;

    return OPCODE_INVALID;
}

bool enviar_instruccion_storage(worker_resources_t* res, t_instruccion * instruccion){
    t_buffer* buffer = buffer_create(0);
    buffer_add_int32(buffer, res->ejecutando_qc_id);
    for (int i = 0; i < list_size(instruccion->lista_operandos); i++) {
        char* operando = (char*) list_get(instruccion->lista_operandos, i);
        if (operando == NULL) continue;
        buffer_add_string(buffer, operando);
    }

    t_package* paquete = create_package(
        obtener_opcode(instruccion->operador), 
        buffer
    );

    send_package(res->storage_fd, paquete);
    destroy_package(paquete);

    return escuchar_storage(res, NULL);
}

void interrumpir_ejecucion(qc_t* qc, int socket_cliente, t_logger* logger, char* motivo_interrupcion){
    t_buffer* buffer = buffer_create(0);
    buffer_add_int32(buffer, qc->pc);
    buffer_add_string(buffer, motivo_interrupcion ? motivo_interrupcion : "");

    t_package * paquete = create_package(WORKER_INTERRUPT, buffer);

    send_package(socket_cliente, paquete);
    destroy_package(paquete);

	loggear_info(logger, "Interrupción de ejecucion del QC %s", qc->path);
	qc_destroy(qc);
	return;
}

void send_to_master(worker_resources_t* res, char* file_tag, char* lectura){
    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer, file_tag);
    buffer_add_string(buffer, lectura);
    t_package* paquete = create_package(QUERY_READ, buffer);
    send_package(res->master_fd, paquete);
    destroy_package(paquete);
}

void finalizar_ejecucion(qc_t* qc, worker_resources_t* res, char* motivo){
    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer, motivo);
    t_package * paquete = create_package(END_QUERY, buffer);
    loggear_info(res->base.logger, "Finalizando ejecucion del QC %s", qc->path);
    send_package(res->master_fd, paquete);
    destroy_package(paquete);
	qc_destroy(qc);
	return;
}

bool ejecutar_flush(worker_resources_t* res, t_instruccion* instruccion){
    char* file_tag = list_get(instruccion->lista_operandos, 0);

    t_list* paginas_por_file_tag = obtener_paginas_por_file_tag(MEMORIA_INTERNA->tabla_frames, file_tag);
    t_list* paginas_modificadas = obtener_paginas_modificadas(paginas_por_file_tag);

    list_destroy(paginas_por_file_tag);
    //Si no hay paginas modificadas, no hago nada.
    if (!list_size(paginas_modificadas)){
        list_destroy(paginas_modificadas);        
        return true;
    }

    for (int i = 0; i < list_size(paginas_modificadas); i++){
        t_frame* pagina = list_get(paginas_modificadas, i);
        bool resultado = enviar_pagina_storage(res, pagina);
        if (!resultado){
            list_destroy(paginas_modificadas);
            return false;
        }
        pagina->modificada = false;
    }
    list_destroy(paginas_modificadas);
    return true;
}

bool flushear_todo(worker_resources_t* res){
    t_list* paginas_modificadas = obtener_paginas_modificadas(MEMORIA_INTERNA->tabla_frames);

    if (!list_size(paginas_modificadas)) {
        list_destroy(paginas_modificadas);
        return true;
    }

    for (int i = 0; i < list_size(paginas_modificadas); i++){
        t_frame* pagina = list_get(paginas_modificadas, i);
        bool resultado = enviar_pagina_storage(res, pagina);

        if (!resultado) {
            list_destroy(paginas_modificadas);
            return false;
        }
        pagina->modificada = false;
    }
    list_destroy(paginas_modificadas);
    return true;
}

bool inicializar(worker_resources_t* res, int argc, char* argv[]) {
    res->base.logger = logger_create("WORKER.log", "WORKER", true, LOG_LEVEL_INFO);
    res->base.config = config_create(argv[1]);

    if (argc != 3) {
        loggear_error(res->base.logger, "Error al pasar parametros.");
        return false;
    }

    res->master_fd = -1;
    res->storage_fd = -1;
    res->tam_pagina = -1;
    res->ejecutando_qc_id = -1;
    res->worker_id = atoi(argv[2]);

    pthread_mutex_init(&res->mutex_interrupcion, NULL);

    if (!res->base.config) {
        loggear_error(res->base.logger, "No se pudo abrir src/.config del Worker");
        return false;
    }
    return true;
}

bool conectar_a_master(worker_resources_t* res) {
    char* ip_master = config_get_string_value(res->base.config, KEY_IP_MASTER);
    char* puerto_master = config_get_string_value(res->base.config, KEY_PUERTO_MASTER);

    res->master_fd = crear_conexion(ip_master, puerto_master);
    if (res->master_fd < 0) {
        loggear_error(res->base.logger, "Fallo la conexión al Master (%s:%s)", ip_master, puerto_master);
        return false;
    }

    // Enviar handshake con Worker ID
    bool resultado = realizar_handshake_worker(res->master_fd, res->worker_id, res->base.logger);

    if (!resultado){
        return false;
    }

    loggear_info(res->base.logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);

    return true;
}

bool conectar_interrupter_master(worker_resources_t* res){
    char* ip_master = config_get_string_value(res->base.config, KEY_IP_MASTER);
    char* puerto_master = config_get_string_value(res->base.config, KEY_PUERTO_MASTER);

    res->interrupter_fd = crear_conexion(ip_master, puerto_master);
    if (res->master_fd < 0) {
        loggear_error(res->base.logger, "Fallo la conexión Interrupter a Master (%s:%s)", ip_master, puerto_master);
        return false;
    }

    bool result = realizar_handshake_interrupt(res->interrupter_fd, res->worker_id, res->base.logger);

    if (!result){
        return false;
    }

    loggear_info(res->base.logger, "## Conexión Interrupter a Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);

    return true;
}

bool conectar_a_storage(worker_resources_t* res) {
    char* ip_storage = config_get_string_value(res->base.config, KEY_IP_STORAGE);
    char* puerto_storage = config_get_string_value(res->base.config, KEY_PUERTO_STORAGE);

    res->storage_fd = crear_conexion(ip_storage, puerto_storage);
    if (res->storage_fd < 0) {
        loggear_error(res->base.logger, "Fallo la conexión a Storage %s:%s", ip_storage, puerto_storage);
        return false;
    }

    bool result = realizar_handshake_storage(res);

    if (!result){
        return false;
    }

    loggear_info(res->base.logger, "## Conexión a Storage exitosa. IP: %s, Puerto: %s", ip_storage, puerto_storage);
    return true;
}

bool conectar_a_servidores(worker_resources_t* res) {
    if (!conectar_a_master(res)) return false;
    if (!conectar_interrupter_master(res)) return false;
    if (!conectar_a_storage(res)) return false;
    return true;
}

bool realizar_handshake_worker(int socket, int32_t worker_id, t_logger* logger) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_int32(buffer, worker_id);

    t_package* paquete = create_package(HANDSHAKE, buffer);
    send_package(socket, paquete);
    destroy_package(paquete);

    loggear_info(logger, "Handshake enviado al Master con Worker ID: %d", worker_id);

    t_package* package = recv_package(socket);

    if (package == NULL) {
        return false;
    }

    if (package->opcode != HANDSHAKE_OK) {
        loggear_error(logger, "Worker no recibio OK handshake de Master");
        destroy_package(package);
        return false;
    }
    destroy_package(package);

    return true;
}

bool realizar_handshake_interrupt(int socket, int32_t worker_id, t_logger* logger) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER_INTERRUPT;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_int32(buffer, worker_id);

    t_package* paquete = create_package(HANDSHAKE, buffer);
    send_package(socket, paquete);
    destroy_package(paquete);
    
    loggear_info(logger, "Handshake Interrupt enviado al Master con Worker ID: %d", worker_id);

    t_package* package = recv_package(socket);

    if (package == NULL) {
        return false;
    }

    if (package->opcode != HANDSHAKE_OK) {
        loggear_error(logger, "Worker Interrupt no recibio OK handshake de Master %d", worker_id);
        destroy_package(package);
        return false;
    }
    destroy_package(package);

    return true;
}

bool realizar_handshake_storage(worker_resources_t * res) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_int32(buffer, res->worker_id);

    t_package* paquete = create_package(HANDSHAKE, buffer);
    send_package(res->storage_fd, paquete);
    destroy_package(paquete);

    loggear_info(res->base.logger, "Handshake enviado al Storage");

    t_package* package = recv_package(res->storage_fd);

    if (package == NULL) {
        return false;
    }

    if (package->opcode != HANDSHAKE_OK) {
        loggear_error(res->base.logger, "Worker no recibio OK handshake de Storage");
        destroy_package(package);
        return false;
    }

    res->tam_pagina = buffer_read_int32(package->buffer);
    destroy_package(package);

    return true;
}

void set_interruption(void* args) {
    interruption_args_t* int_args = (interruption_args_t*) args;
    int fd_interrupt = int_args->fd;
    
    while (*(int_args->ejecutar)) {
        t_package* result = recv_package(fd_interrupt);
        if (result != NULL) { 
            pthread_mutex_lock(&resources.mutex_interrupcion);
            *(int_args->motivo) = buffer_read_string(result->buffer);
            *(int_args->interruption_flag) = true;
            pthread_mutex_unlock(&resources.mutex_interrupcion);
            destroy_package(result);
        } else if (*(int_args->ejecutar)) { // Si recv devuelve NULL y no es por cierre programado
            loggear_warning(resources.base.logger, "Se perdió la conexión de interrupciones con el Master.");
            break;
        }
    }
}

void qc_destroy(qc_t * qc) {
    if (!qc) return;

    if (qc->instrucciones){
        list_destroy_and_destroy_elements(qc->instrucciones, (void*) instruccion_destroy);
    }

    if (qc->path){
        free(qc->path);
    }

    free(qc);
}

void instruccion_destroy(t_instruccion* inst) {
    if (!inst) return;
    if (inst->operador) free(inst->operador);
    if (inst->lista_operandos){
        list_destroy_and_destroy_elements(inst->lista_operandos, free);
    }
    free(inst);
}

void liberar_recursos(worker_resources_t* res) {
    if (seguir_ejecutando_interrupciones) {
        seguir_ejecutando_interrupciones = false;
        liberar_conexion(res->interrupter_fd); // Cierra el socket para que recv() en el hilo se desbloquee
        pthread_join(hilo_interrupter, NULL); // Espera a que el hilo termine
    }

    liberar_conexion(res->master_fd);
    liberar_conexion(res->storage_fd);
    destruir_memoria(MEMORIA_INTERNA);
    if (res->base.config) config_destroy(res->base.config);
    if (res->base.logger) logger_destroy(res->base.logger);
    pthread_mutex_destroy(&res->mutex_interrupcion);
}