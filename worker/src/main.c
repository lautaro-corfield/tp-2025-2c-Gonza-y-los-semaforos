#include <main.h>
// --- Main ---
int main(int argc, char* argv[]) {
    worker_resources_t resources = {0};
    worker_execution_context_t context = { .query = NULL, .lines_processed = 0 };

    if (!inicializar(&resources, argc, argv)) {
        liberar_recursos(&resources);
        abort();
    }

    if (!conectar_a_servidores(&resources)) {
        liberar_recursos(&resources);
        abort();
    }

    loggear_info(resources.base.logger, "Worker listo para recibir queries.");

    bool *interrupcion = false;
    bool *ejecutando = false;
    //Creamos un hilo especifico para escuchar interrupciones.
    pthread_t hilo_interrupter;
    pthread_create(&hilo_interrupter, NULL, (void*) set_interruption, (resources.interrupter_fd, &interrupcion));
    pthread_detach(hilo_interrupter);

	while (true){	
		//Logica de eschuchar asignacion de QC
		loggear_info(resources.base.logger, "Esperando asignacion de QC");
		qc_resources_t* qc = recibir_query(resources.master_fd, resources.base.logger); //Se queda en espera a que le asignen un QC
		
		if (qc == NULL){
		    loggear_info(resources.base.logger, "Error, QC es NULL");
			break;
		}
		
		loggear_info(resources.base.logger, "QC %s asignado", qc->path);
		
		do {
			//Logica de ejecucion de QC
			t_instruccion* instruccion = obtener_siguiente_instruccion(qc);
			ejecutando = ejecutar_instruccion(instruccion, resources.master_fd);

			//Logica de eschuchar interrupcion de QC
			pthread_mutex_lock(&mutex_interrupcion);
			if (interrupcion){
				interrupcion = false;
				pthread_mutex_unlock(&mutex_interrupcion);
				loggear_info(resources.base.logger, "Atendiendo interrupción");			
				
				finalizar_ejecucion(qc, resources.master_fd, resources.base.logger);

				ejecutando = false; // Solo para salir del do-while
			} else {
				pthread_mutex_unlock(&mutex_interrupcion);
			}
			
		} while (ejecutando);


        // Debemos mandarle algo tipado tipo FIN DE QUERY ?
		int32_t value = 2;
		send(conexion_principal, &value, sizeof(int32_t), MSG_DONTWAIT);
		log_info(resources.base.logger, "QC %s finalizado", qc->path);
		qc_destroy(qc);
	}
    liberar_recursos(&resources);
    return EXIT_SUCCESS;
}

// --- Implementaciones ---

static qc_t* recibir_query(int socket_cliente, t_logger * logger){
    t_package* package = recv_package(socket_cliente);

    if (package == NULL) {
        return;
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

static qc_t * inicializar_qc(t_buffer data, t_logger *logger){
    qc_t* qc = malloc(sizeof(qc_t));
    qc->path = buffer_read_string(data);
    qc->prioridad = = malloc(sizeof(int));
    buffer_read(data, &qc->prioridad, sizeof(int));
    qc->pc = 0;

    //Leer instrucciones de archivo
    qc->instrucciones = leer_instrucciones_de_archivo(qc->path, logger);
}

static t_list* leer_instrucciones_de_archivo(char* path, t_logger * logger) {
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

static t_instruccion* crear_instruccion(char* operador, char** operandos, int cantidad_operandos) {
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

static t_instruccion* obtener_siguiente_instruccion(qc_t* qc)
{	
	if (qc->pc > list_size(qc->instrucciones)){
		return NULL;
	}
	
	t_instruccion* instruccion = list_get(qc->instrucciones, qc->pc);
	qc->pc++;
	return instruccion;
}

static bool ejecutar_instruccion(t_instruccion* instruccion, int conexion_principal){
	if (instruccion == NULL){
		return false;
	}

    //TO DO: Enviar instruccion al storage.

	return true;
}

void finalizar_ejecucion(qc_t* qc, int socket_cliente, t_logger logger){
    //Cuando finaliza la ejecucion mando el pc.

    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_int32(buffer, qc->pc);

    t_package * paquete = create_package(HANDSHAKE, buffer);

    send_package(socket, paquete);

	log_info(logger, "Finalizando ejecucion del QC %s", qc->path);
	qc_destroy(qc);
	return;
}


static void process_master_request(worker_resources_t* res, worker_execution_context_t* ctx) {
    t_package* package = recv_package(res->master_fd);

    if (package == NULL) {
        // No hay datos o error (EAGAIN), normal en modo no bloqueante
        return;
    }

    switch (package->opcode){
        case QUERY_REQUEST:
            loggear_info(res->base.logger, "Recibida nueva query.");
            start_new_query(res, ctx, package);
            break;
        case WORKER_PREEMPT:
            loggear_info(res->base.logger, "Recibida orden de desalojo (PREEMPT).");
            handle_preemption(res, ctx);
            break;
        default:
            loggear_warning(res->base.logger, "Opcode %d no reconocido.", package->opcode);
            break;
    }

    destroy_package(package);
}

static void do_work_unit(worker_resources_t* res, worker_execution_context_t* ctx) {
    if (ctx->query == NULL) return;

    FILE* query_file = fopen(ctx->query->path, "r");
    if (query_file == NULL) {
        loggear_error(res->base.logger, "No se pudo abrir el archivo de query: %s", ctx->query->path);
        ctx->query->status = QUERY_FINISHED; // Marcar como terminada para evitar reintentos
        return;
    }

    char line[256];
    int current_line = 0;
    bool instruction_found = false;

    // Buscar la instrucción correspondiente a la línea actual
    while (fgets(line, sizeof(line), query_file)) {
        if (current_line == ctx->lines_processed) {
            instruction_found = true;
            break;
        }
        current_line++;
    }

    if (instruction_found) {
        // Procesar la instrucción
        char instruction[64];
        int value;
        if (sscanf(line, "%s %d", instruction, &value) == 2) {
            if (strcmp(instruction, "CALCULATE") == 0) {
                loggear_info(res->base.logger, "[QID: %d] Ejecutando CALCULATE %d ms", ctx->query->query_id, value);
                usleep(value * 1000); // usleep toma microsegundos
            } else if (strcmp(instruction, "READ") == 0) {
                loggear_info(res->base.logger, "[QID: %d] Ejecutando READ %d bloques", ctx->query->query_id, value);
                // Simular I/O
            } else if (strcmp(instruction, "WRITE") == 0) {
                loggear_info(res->base.logger, "[QID: %d] Ejecutando WRITE %d bloques", ctx->query->query_id, value);
                // Simular I/O
            }
        } else {
            loggear_warning(res->base.logger, "[QID: %d] Instrucción mal formada en línea %d: %s", ctx->query->query_id, current_line, line);
        }
        ctx->lines_processed++; // Avanzar a la siguiente línea para el próximo ciclo
    } else {
        // Si no se encontró la instrucción, es que llegamos al final del archivo
        loggear_info(res->base.logger, "Query %d finalizada.", ctx->query->query_id);
        
        t_package* result_pkg = create_package(QUERY_RESULT, NULL);
        send_package(res->master_fd, result_pkg);
        destroy_package(result_pkg);

        free(ctx->query->path);
        free(ctx->query);
        ctx->query = NULL;
        ctx->lines_processed = 0;
    }

    fclose(query_file);
}

static void handle_preemption(worker_resources_t* res, worker_execution_context_t* ctx) {
    if (ctx->query == NULL) return;

    loggear_info(res->base.logger, "Pausando query %d en línea %d.", ctx->query->query_id, ctx->lines_processed);
    ctx->query->status = QUERY_PAUSED;

    // Enviar contexto de ejecución al Master para context switch
    t_buffer* context_buffer = buffer_create(0);
    buffer_add(context_buffer, &ctx->query->query_id, sizeof(uint32_t));
    int program_counter = ctx->lines_processed; // Simplificado: PC = líneas procesadas
    buffer_add(context_buffer, &program_counter, sizeof(int));
    buffer_add(context_buffer, &ctx->lines_processed, sizeof(int));
    buffer_add_string(context_buffer, "PAUSED");

    t_package* context_pkg = create_package(PREEMPT_CONTEXT, context_buffer);
    send_package(res->master_fd, context_pkg);
    destroy_package(context_pkg);

    loggear_info(res->base.logger, "Enviado contexto de ejecución al Master (QID: %d, PC: %d, LP: %d)",
                ctx->query->query_id, program_counter, ctx->lines_processed);

    // Confirmar al Master que se ha pausado
    t_package* ack_pkg = create_package(PREEMPT_ACK, NULL);
    send_package(res->master_fd, ack_pkg);
    destroy_package(ack_pkg);

    // La query actual está en pausa, pero el contexto se mantiene.
    // El worker ahora está listo para recibir una nueva query (de mayor prioridad).
}

static void start_new_query(worker_resources_t* res, worker_execution_context_t* ctx, t_package* pkg) {
    // Si había una query pausada, la descartamos (simplificación)
    if (ctx->query != NULL && ctx->query->status == QUERY_PAUSED) {
        loggear_info(res->base.logger, "Descartando query pausada %d para empezar una nueva.", ctx->query->query_id);
        free(ctx->query->path);
        free(ctx->query);
    }

    // Deserializar la nueva query del paquete
    ctx->query = malloc(sizeof(qc_t));
    buffer_read(pkg->buffer, &ctx->query->query_id, sizeof(uint32_t));
    ctx->query->path = buffer_read_string(pkg->buffer);
    buffer_read(pkg->buffer, &ctx->query->prioridad, sizeof(uint32_t));

    // Leer contexto de ejecución para context switch
    int program_counter, lines_processed;
    buffer_read(pkg->buffer, &program_counter, sizeof(int));
    buffer_read(pkg->buffer, &lines_processed, sizeof(int));
    char* current_instruction = buffer_read_string(pkg->buffer);

    ctx->query->status = QUERY_EXECUTING;
    ctx->lines_processed = lines_processed; // Reanudar desde donde se quedó

    loggear_info(res->base.logger, "Iniciando ejecución de query %d (Prioridad: %d, Path: '%s', PC: %d, LP: %d, Instr: %s).",
                 ctx->query->query_id, ctx->query->prioridad, ctx->query->path,
                 program_counter, ctx->lines_processed, current_instruction);

    free(current_instruction);
}


static bool inicializar(worker_resources_t* res, int argc, char* argv[]) {

    // Generar nombre de archivo de log con timestamp
    char log_filename[64];
    time_t now = time(NULL);
    strftime(log_filename, sizeof(log_filename), "worker_log_%Y%m%d_%H%M%S.log", localtime(&now));

    res->base.logger = logger_create(log_filename, "WORKER", true, LOG_LEVEL_INFO);
    res->base.config = config_create(argv[1]);

    if (argc != 3) {
        loggear_error(res->base.logger, "Error al pasar parametros.");
        return false;
    }

    res->master_fd = -1;
    res->storage_fd = -1;
    res->worker_id = argv[2];

    if (!res->base.config) {
        loggear_error(res->base.logger, "No se pudo abrir src/.config del Worker");
        return false;
    }
    return true;
}

static bool conectar_a_master(worker_resources_t* res) {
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

static bool conectar_interrupter_master(worker_resources_t* res){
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

static bool conectar_a_storage(worker_resources_t* res) {
    char* ip_storage = config_get_string_value(res->base.config, KEY_IP_STORAGE);
    char* puerto_storage = config_get_string_value(res->base.config, KEY_PUERTO_STORAGE);

    res->storage_fd = crear_conexion(ip_storage, puerto_storage);
    if (res->storage_fd < 0) {
        loggear_error(res->base.logger, "Fallo la conexión a Storage %s:%s", ip_storage, puerto_storage);
        return false;
    }

    // Handshake con Storage - solo identificación como Worker
    // autentificarse(res->storage_fd, MODULO_WORKER);

    loggear_info(res->base.logger, "## Conexión a Storage exitosa. IP: %s, Puerto: %s", ip_storage, puerto_storage);
    return true;
}

static bool conectar_a_servidores(worker_resources_t* res) {
    if (!conectar_a_master(res)) return false;
    if (!conectar_interrupter_master(res)) return false;
    // if (!conectar_a_storage(res)) return false; // Deshabilitado para pruebas sin storage
    return true;
}

static void realizar_handshake_worker(int socket, const char* worker_id, t_logger* logger) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_WORKER;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_string(buffer, worker_id);

    t_package* paquete = create_package(HANDSHAKE, buffer);
    send_package(socket, paquete);
    destroy_package(paquete);

    loggear_info(logger, "Handshake enviado al Master con Worker ID: %s", worker_id);
}

void set_interruption(int fd_interrupt, bool *interruption){
    // Si hay interrupcion deberia dejar de escuchar ?
    while(true){
        t_package* result = recv_package(fd_interrupt);
        if (result == 1){
            *interruption = true;
        }
    }
}


static void liberar_recursos(worker_resources_t* res) {
    liberar_conexion(res->master_fd);
    liberar_conexion(res->storage_fd);
    if (res->base.config) config_destroy(res->base.config);
    if (res->base.logger) logger_destroy(res->base.logger);
}