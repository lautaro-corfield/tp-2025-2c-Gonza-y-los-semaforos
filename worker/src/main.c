#include <main.h>
// --- Main ---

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

    loggear_info(resources.base.logger, "Worker listo para recibir queries.");

    bool interrupcion = false;
    bool ejecutando = false;

    //Creamos un hilo especifico para escuchar interrupciones.
    interruption_args_t* int_args = malloc(sizeof(interruption_args_t));
    int_args->fd = resources.interrupter_fd;
    int_args->interruption_flag = &interrupcion;

    pthread_t hilo_interrupter;
    pthread_create(&hilo_interrupter, NULL, (void*) set_interruption, int_args);
    pthread_detach(hilo_interrupter);

	while (true){
		//Logica de eschuchar asignacion de QC
		loggear_info(resources.base.logger, "Esperando asignacion de QC");
		qc_t* qc = recibir_query(resources.master_fd, resources.base.logger); //Se queda en espera a que le asignen un QC
		
		if (qc == NULL){
		    loggear_info(resources.base.logger, "Error, QC es NULL");
			break;
		}
		
		loggear_info(resources.base.logger, "QC %s asignado", qc->path);
		
		do {
			//Logica de ejecucion de QC
			t_instruccion* instruccion = obtener_siguiente_instruccion(qc);
			ejecutando = ejecutar_instruccion(&resources, instruccion, resources.master_fd, qc);

			//Logica de eschuchar interrupcion de QC
			pthread_mutex_lock(&resources.mutex_interrupcion);
			if (interrupcion){
				interrupcion = false;
				pthread_mutex_unlock(&resources.mutex_interrupcion);
				loggear_info(resources.base.logger, "Atendiendo interrupción");			
				
				interrumpir_ejecucion(qc, resources.master_fd, resources.base.logger);

				ejecutando = false; // Solo para salir del do-while
			} else {
				pthread_mutex_unlock(&resources.mutex_interrupcion);
			}
			
		} while (ejecutando);
	}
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
            loggear_info(logger, "Recibida nueva query.");
            qc_t* qc = inicializar_qc(package->buffer, logger);
            return qc;  
            break;
        default:
            break;
    }

    return NULL;
}

qc_t * inicializar_qc(t_buffer* data, t_logger *logger){
    qc_t* qc = malloc(sizeof(qc_t));
    qc->path = buffer_read_string(data);
    qc->prioridad = malloc(sizeof(int));
    buffer_read(data, qc->prioridad, sizeof(int));
    qc->pc = 0;

    //Leer instrucciones de archivo
    qc->instrucciones = leer_instrucciones_de_archivo(qc->path, logger);

    return qc;
}
 
t_list* leer_instrucciones_de_archivo(char* path, t_logger * logger) {
    t_list* instrucciones = list_create();
    FILE* archivo = fopen(path, "r");
    if (archivo == NULL) {
        loggear_info(logger, "Error ar intentar leer instrucciones desde archivo.");
        return instrucciones;
    }

    char linea[256];
    while (fgets(linea, sizeof(linea), archivo) != NULL) {
        linea[strcspn(linea, "\n")] = 0;
        // Ignorar líneas vacías
        if (strlen(linea) == 0) continue;

        char* tokens[16];  // max 16 tokens por línea
        int token_count = 0;

        char* token = strtok(linea, " ");
        while (token && token_count < 16) {
            tokens[token_count++] = token;
            token = strtok(NULL, " ");
        }

        if (token_count == 0) continue;

        char* operador = tokens[0];
        char** operandos = &tokens[1];
        int cantidad_operandos = token_count - 1;

        t_instruccion* inst = crear_instruccion(operador, operandos, cantidad_operandos);
        list_add(instrucciones, inst);
    }

    fclose(archivo);
    return instrucciones;
}

t_instruccion* crear_instruccion(char* operador, char** operandos, int cantidad_operandos) {
    t_instruccion* inst = malloc(sizeof(t_instruccion));
    inst->operador = strdup(operador);
    inst->cantidad_operandos = cantidad_operandos;

    if (cantidad_operandos > 0) {
        inst->operandos = malloc(sizeof(char*) * cantidad_operandos);
        for (int i = 0; i < cantidad_operandos; i++) {
            inst->operandos[i] = strdup(operandos[i]);
        }
    } else {
        inst->operandos = NULL;
    }

    return inst;
}

t_instruccion* obtener_siguiente_instruccion(qc_t* qc){	
	if (qc->pc > list_size(qc->instrucciones)){
		return NULL;
	}
	
	t_instruccion* instruccion = list_get(qc->instrucciones, qc->pc);
	qc->pc++;
	return instruccion;
}

bool ejecutar_instruccion(worker_resources_t* res, t_instruccion* instruccion, int conexion_principal, qc_t * qc) {
    if (instruccion == NULL){
        return false;
    }

    loggear_info(res->base.logger, "Ejecutando instrucción: %s", instruccion->operador);

    //TO DO: Memoria virtual (PARA WRITE/READ)
    if (strcmp(instruccion->operador, "CREATE") == 0 ||
        strcmp(instruccion->operador, "TRUNCATE") == 0 ||
        strcmp(instruccion->operador, "TAG") == 0) {

        send_to_storage(res, instruccion->operador, instruccion->operandos, instruccion->cantidad_operandos);
        return escuchar_storage(res, NULL);

    } else if (strcmp(instruccion->operador, "WRITE") == 0) {

        char* escritura = NULL;
        bool result = escuchar_storage(res, &escritura); // TO-DO: Implementar lógica de memoria virtual
        free(escritura);
        return result;

    } else if (strcmp(instruccion->operador, "READ") == 0) {

        char* lectura = NULL;
        bool result = escuchar_storage(res, &lectura); // TO-DO: Implementar lógica de memoria virtual
        free(lectura);
        return result;

    } else if (
        strcmp(instruccion->operador, "FLUSH") == 0 ||
        strcmp(instruccion->operador, "COMMIT") == 0) {
        return true;
    } else if (strcmp(instruccion->operador, "END") == 0) {
        finalizar_ejecucion(qc, res->master_fd, res->base.logger);
        return false;
    }

    return false;
}

void send_to_storage(worker_resources_t* res, char* operador, char** operandos, int cantidad_operandos){
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    char* operandos_unidos = unir_operandos(operandos, cantidad_operandos);
    buffer_add_string(buffer, operador);
    buffer_add_string(buffer, operandos_unidos);
    free(operandos_unidos);
    t_package* paquete = create_package(QUERY_REQUEST, buffer);
    send_package(res->storage_fd, paquete);
    destroy_package(paquete);
}

bool escuchar_storage(worker_resources_t * res, char **informacion){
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
                loggear_warning(res->base.logger, "Error al ejecutar instrucción.");
                destroy_package(paquete);
                return false;
            case WRITE_CORRECTLY:
            case READ_CORRECTLY:
                if (informacion != NULL) {
                    *informacion = buffer_read_string(paquete->buffer);
                    loggear_info(res->base.logger, "Lectura/Escritura: %s", *informacion);
                }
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

void interrumpir_ejecucion(qc_t* qc, int socket_cliente, t_logger* logger){
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_int32(buffer, qc->pc);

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

    t_package * paquete = create_package(QUERY_FINISHED, buffer);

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
    res->worker_id = argv[2];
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

    realizar_handshake_worker(res->interrupter_fd, res->worker_id, res->base.logger);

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

    realizar_handshake_storage(res->storage_fd, res->base.logger);

    loggear_info(res->base.logger, "## Conexión a Storage exitosa. IP: %s, Puerto: %s", ip_storage, puerto_storage);
    return true;
}

bool conectar_a_servidores(worker_resources_t* res) {
    if (!conectar_a_master(res)) return false;
    if (!conectar_interrupter_master(res)) return false;
    if (!conectar_a_storage(res)) return false;
    return true;
}

void realizar_handshake_worker(int socket, const char* worker_id, t_logger* logger) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_string(buffer, worker_id);

    t_package* paquete = create_package(HANDSHAKE, buffer);
    send_package(socket, paquete);
    destroy_package(paquete);

    loggear_info(logger, "Handshake enviado al Master con Worker ID: %s", worker_id);
}

void realizar_handshake_storage(int socket, t_logger* logger) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));

    t_package* paquete = create_package(HANDSHAKE, buffer);
    send_package(socket, paquete);
    destroy_package(paquete);

    loggear_info(logger, "Handshake enviado al Storage");
}

void set_interruption(void* args){
    interruption_args_t* int_args = (interruption_args_t*) args;
    int fd_interrupt = int_args->fd;
    bool* interruption = int_args->interruption_flag;
    free(int_args);
    // Si hay interrupcion deberia dejar de escuchar ?
    while(true){
        t_package* result = recv_package(fd_interrupt);
        if (result != NULL){ // Asumimos que cualquier paquete es una interrupción
            *interruption = true;
            destroy_package(result);
        }
    }
}

char* unir_operandos(char** operandos, int cantidad) {
    if (cantidad == 0) return NULL;

    size_t total_len = 0;
    for (int i = 0; i < cantidad; i++) {
        total_len += strlen(operandos[i]) + 1;
    }

    // Reservar memoria
    char* resultado = malloc(total_len);
    if (!resultado) return NULL;

    resultado[0] = '\0';

    for (int i = 0; i < cantidad; i++) {
        strcat(resultado, operandos[i]);
        if (i < cantidad - 1) strcat(resultado, " ");
    }

    return resultado;
}

void liberar_recursos(worker_resources_t* res) {
    liberar_conexion(res->master_fd);
    liberar_conexion(res->storage_fd);
    if (res->base.config) config_destroy(res->base.config);
    if (res->base.logger) logger_destroy(res->base.logger);
}