#include <utils/logger.h>
#include <commons/config.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/commons_structs.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h> // Para el timestamp
#include <stdio.h> // Para FILE*

// --- Structs y Prototipos ---

// Contexto de la query que se está ejecutando
typedef struct {
    qc_t* query;
    int lines_processed; // Ejemplo de estado: líneas procesadas de un archivo
} worker_execution_context_t;


static bool inicializar(worker_resources_t* res, int argc, char* argv[]);
static bool conectar_a_servidores(worker_resources_t* res);
static void realizar_handshake_worker(int socket, const char* worker_id, t_logger* logger);
static void liberar_recursos(worker_resources_t* res);

// --- Lógica del Worker ---
static void process_master_request(worker_resources_t* res, worker_execution_context_t* ctx);
static void do_work_unit(worker_resources_t* res, worker_execution_context_t* ctx);
static void handle_preemption(worker_resources_t* res, worker_execution_context_t* ctx);
static void start_new_query(worker_resources_t* res, worker_execution_context_t* ctx, t_package* pkg);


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

    // Hacemos el socket no bloqueante para el ciclo de instrucción
    fcntl(resources.master_fd, F_SETFL, O_NONBLOCK);

    loggear_info(resources.base.logger, "Worker listo para recibir queries.");

    while(1){
        // 1. Chequear mensajes del Master (interrupciones)
        process_master_request(&resources, &context);

        // 2. Ejecutar una unidad de trabajo si hay una query activa
        if (context.query != NULL && context.query->status == QUERY_EXECUTING) {
            do_work_unit(&resources, &context);
        }

        // Pequeña pausa para no saturar la CPU
        usleep(100000); // 100ms
    }

    liberar_recursos(&resources);
    return EXIT_SUCCESS;
}

// --- Implementaciones ---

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

static void liberar_recursos(worker_resources_t* res) {
    liberar_conexion(res->master_fd);
    liberar_conexion(res->storage_fd);
    if (res->base.config) config_destroy(res->base.config);
    if (res->base.logger) logger_destroy(res->base.logger);
}