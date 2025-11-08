#include <main.h>
// --- Main ---

t_memoria* MEMORIA_INTERNA = NULL;

int main(int argc, char* argv[]) {
    worker_resources_t resources = {0};

    if (!inicializar(&resources, argc, argv)) {
        liberar_recursos(&resources);
        abort();
    }

    if (!conectar_a_servidores(&resources)) {
        liberar_recursos(&resources);
        abort();
    }

    int tam_memoria_total = config_get_int_value(resources.base.config, KEY_TAM_MEMORIA);
    
    if (!inicializar_memoria(&resources, tam_memoria_total)){
        liberar_recursos(&resources);
        abort();
    }

    loggear_info(resources.base.logger, "Worker listo para recibir queries.");

    int retardo_memoria_seconds = config_get_int_value(resources.base.config, KEY_RETARDO_MEMORIA) / 1000;

    bool ejecutando = true;

    //Creamos un hilo especifico para escuchar interrupciones.
    bool interrupcion_flag = false;
    char* motivo_interrupcion = NULL;

    interruption_args_t* int_args = malloc(sizeof(interruption_args_t));
    int_args->fd = resources.interrupter_fd;
    int_args->interruption_flag = &interrupcion_flag;
    int_args->motivo = &motivo_interrupcion;

    pthread_t hilo_interrupter;
    pthread_create(&hilo_interrupter, NULL, (void*) set_interruption, int_args);
    pthread_detach(hilo_interrupter);

	while (true){
		qc_t* qc = recibir_query(resources.master_fd, resources.base.logger); //Se queda en espera a que le asignen un QC
						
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
                loggear_info(resources.base.logger, "## Query %d: Desalojada por pedido del Master", qc->id);

				interrumpir_ejecucion(qc, resources.master_fd, resources.base.logger, motivo_interrupcion);

				ejecutando = false; // Solo para salir del do-while
			} else {
				pthread_mutex_unlock(&resources.mutex_interrupcion);
			}
			
		} while (ejecutando);
	}
    free(motivo_interrupcion);
    liberar_recursos(&resources);
    return EXIT_SUCCESS;
}

qc_t* recibir_query(int socket_cliente, t_logger* logger){
    t_package* package = recv_package(socket_cliente);

    if (package == NULL) {
        return NULL;
    }

    switch (package->opcode){
        case QUERY_REQUEST:
            qc_t* qc = inicializar_qc(package->buffer, logger);
            loggear_info(logger, "## Query %d: Se recibe la Query. El path de operaciones es: %s", qc->id ,qc->path);
            return qc;  
        default:
            break;
    }

    return NULL;
}

qc_t * inicializar_qc(t_buffer* data, t_logger *logger){
    qc_t* qc = malloc(sizeof(qc_t));
    qc->path = buffer_read_string(data);
    qc->pc = buffer_read_int32(data);
    qc->id = buffer_read_int32(data);

    qc->instrucciones = leer_instrucciones_de_archivo(qc->path, logger);

    return qc;
}
 
t_list* leer_instrucciones_de_archivo(char* path, t_logger * logger) {
    t_list* instrucciones = list_create();
    FILE* archivo = fopen(path, "r");
    if (archivo == NULL) {
        loggear_info(logger, "Error al intentar leer instrucciones desde archivo.");
        abort();
    }

    char linea[256];
    while (fgets(linea, sizeof(linea), archivo) != NULL) {
        linea[strcspn(linea, "\n")] = 0;
        if (strlen(linea) == 0) continue;

        char linea_copia[256];
        strcpy(linea_copia, linea);

        char* operador = strtok(linea, " ");
        if (operador == NULL) continue;

        char* resto = linea_copia + strlen(operador);
        while (*resto == ' ') resto++;
        char* operandos = strdup(resto);

        // Crear lista de operandos
        t_list* lista_operandos = list_create();
        char* token = strtok(resto, " ");
        while (token != NULL) {
            list_add(lista_operandos, strdup(token));
            token = strtok(NULL, " ");
        }

        int cantidad_operandos = list_size(lista_operandos);

        // Crear instrucción
        t_instruccion* inst = malloc(sizeof(t_instruccion));
        inst->operador = strdup(operador);
        inst->cantidad_operandos = cantidad_operandos;
        inst->lista_operandos = lista_operandos;
        inst->operandos = operandos;

        list_add(instrucciones, inst);
    }

    fclose(archivo);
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
        return false;
    }

    //TO DO: Memoria virtual (PARA WRITE/READ)

    send_to_storage(res, instruccion);
    if (strcmp(instruccion->operador, "CREATE") == 0 ||
        strcmp(instruccion->operador, "TRUNCATE") == 0 ||
        strcmp(instruccion->operador, "TAG") == 0 || 
        strcmp(instruccion->operador, "DELETE") == 0){

        return escuchar_storage(res, NULL);

    } else if (strcmp(instruccion->operador, "WRITE") == 0) {

        /*
            1. Busco en memoria si tengo ese filetag cargado, si no lo tengo entonces lo inicializo.
            2. Escribo en la memoria el contenido, si me faltan paginas entonces desalojo (segun el algoritmo configurado, voy al storage y guardo algunas paginas en el storage y luego las limpio de la memoria)
            3. Escribo en las paginas y ya.
        */
        char* escritura = NULL;
        bool result = escuchar_storage(res, &escritura); // TO-DO: Implementar lógica de memoria virtual
        free(escritura);
        return result;

    } else if (strcmp(instruccion->operador, "READ") == 0) {
        /*
            1. Busco en memoria si tengo ese filetag cargado, si no lo tengo entonces voy al storage a buscarlo.
            2. Si tengo el filetag en memoria, busco a partir de la direccion base, si me faltan paginas voy al storage.
            3. Devuelvo la lectura al master.
        */

        char* file_tag = instruccion->lista_operandos[0];

        bool _cumple_file_tag(t_pagina* pagina){
            return string_contains(pagina->file_tag, file_tag);
        }

        t_pagina* pagina_file = list_find(MEMORIA_INTERNA->tabla_paginas, _cumple_file_tag);
        

        char* lectura = NULL;
        bool result = escuchar_storage(res, &lectura); // TO-DO: Implementar lógica de memoria virtual
        free(lectura);
        return result;

    } else if (
        strcmp(instruccion->operador, "FLUSH") == 0 ||
        strcmp(instruccion->operador, "COMMIT") == 0) {
        return true;
    } else if (strcmp(instruccion->operador, "END") == 0 || instruccion->operador == NULL) {
        finalizar_ejecucion(qc, res->master_fd, res->base.logger);
        return false;
    }

    return false;
}

void send_to_storage(worker_resources_t* res, t_instruccion* instruccion){
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_string(buffer, instruccion->operador);
    buffer_add_string(buffer, instruccion->operandos);
    t_package* paquete = create_package(QUERY_REQUEST, buffer);
    send_package(res->storage_fd, paquete);
    destroy_package(paquete);
}

bool escuchar_storage(worker_resources_t * res, char * informacion){
    while(true){
        t_package* paquete = recv_package(res->storage_fd);

        if (paquete == NULL) {
            loggear_info(res->base.logger, "El Storage se ha desconectado inesperadamente.");
            break;
        }

        switch (paquete->opcode) {
            case INSTRUCTION_EXECUTED_CORRECTLY:
                destroy_package(paquete);
                return true;
            case ERROR_EXECUTING_INSTRUCTION:
                loggear_error(res->base.logger, "Error al ejecutar instrucción.");
                destroy_package(paquete);
                return false;
            case WRITE_CORRECTLY:
            case READ_CORRECTLY:
                informacion = buffer_read_string(paquete->buffer);
                loggear_info(res->base.logger, "Lectura/Escritura: %s", informacion);
                destroy_package(paquete);
                return true;

            default:
                loggear_warning(res->base.logger, "Petición desconocida recibida del storage.");
                destroy_package(paquete);
                return false;
        }
    }

    return false;
}

void interrumpir_ejecucion(qc_t* qc, int socket_cliente, t_logger* logger, const char* motivo_interrupcion){
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_int32(buffer, qc->pc);
    buffer_add_string(buffer, motivo_interrupcion ? motivo_interrupcion : "");

    t_package * paquete = create_package(WORKER_INTERRUPT, buffer);

    send_package(socket_cliente, paquete);

	loggear_info(logger, "Interrupción de ejecucion del QC %s", qc->path);
	qc_destroy(qc);
	return;
}

void finalizar_ejecucion(qc_t* qc, int socket_cliente, t_logger* logger){
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));

    t_package * paquete = create_package(END_QUERY, buffer);

    send_package(socket_cliente, paquete);

	loggear_info(logger, "Finalizando ejecucion del QC %s", qc->path);
	qc_destroy(qc);
	return;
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
    realizar_handshake_worker(res->master_fd, res->worker_id, res->base.logger);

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

    realizar_handshake_interrupt(res->interrupter_fd, res->worker_id, res->base.logger);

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

    realizar_handshake_storage(res);

    loggear_info(res->base.logger, "## Conexión a Storage exitosa. IP: %s, Puerto: %s", ip_storage, puerto_storage);
    return true;
}

bool conectar_a_servidores(worker_resources_t* res) {
    if (!conectar_a_master(res)) return false;
    if (!conectar_interrupter_master(res)) return false;
    if (!conectar_a_storage(res)) return false;
    return true;
}

void realizar_handshake_worker(int socket, int32_t worker_id, t_logger* logger) {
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
}

void realizar_handshake_interrupt(int socket, int32_t worker_id, t_logger* logger) {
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

}

void realizar_handshake_storage(worker_resources_t * res) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));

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

    res->tam_pagina = atoi(buffer_read_string(package->buffer));
}

void set_interruption(void* args) {
    interruption_args_t* int_args = (interruption_args_t*) args;
    int fd_interrupt = int_args->fd;
    bool* interruption = int_args->interruption_flag;
    char* motivo = int_args->motivo;

    free(int_args);

    while (true) {
        t_package* result = recv_package(fd_interrupt);
        if (result != NULL) { 
            free(*motivo);
            *motivo = buffer_read_string(result->buffer);
            *interruption = true;
            destroy_package(result);
        }
    }
}

bool inicializar_memoria(worker_resources_t *res, int tamanio_total) {
    int tamanio_pagina = res->tam_pagina;

    if (tamanio_total % tamanio_pagina != 0) {
        loggear_error(res->base.logger, "El tamaño total de memoria (%d) no es múltiplo del tamaño de página (%d).", tamanio_total, tamanio_pagina);
        return false;
    }

    MEMORIA_INTERNA = malloc(sizeof(t_memoria));
    MEMORIA_INTERNA->tamanio_total = tamanio_total;
    MEMORIA_INTERNA->tamanio_pagina = tamanio_pagina;
    MEMORIA_INTERNA->cantidad_paginas = tamanio_total / tamanio_pagina;
    MEMORIA_INTERNA->bloque_memoria = malloc(tamanio_total);
    MEMORIA_INTERNA->tabla_paginas = list_create();

    loggear_info(res->base.logger, "Memoria inicializada correctamente: %d bytes totales, %d bytes por página, %d páginas.",
             tamanio_total, tamanio_pagina, MEMORIA_INTERNA->cantidad_paginas);

    return true;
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
    if (inst->operandos) free(inst->operandos);
    if (inst->lista_operandos){
        list_destroy_and_destroy_elements(inst->lista_operandos, free);
    }
    free(inst);
}

void destruir_memoria() {
    if (!MEMORIA_INTERNA) return;
    if (!list_is_empty(MEMORIA_INTERNA->tabla_paginas)){
        list_destroy_and_destroy_elements(MEMORIA_INTERNA->tabla_paginas, free);
    }
    free(MEMORIA_INTERNA->bloque_memoria);
    free(MEMORIA_INTERNA);
}

void liberar_recursos(worker_resources_t* res) {
    liberar_conexion(res->master_fd);
    liberar_conexion(res->storage_fd);
    destruir_memoria();
    if (res->base.config) config_destroy(res->base.config);
    if (res->base.logger) logger_destroy(res->base.logger);
}