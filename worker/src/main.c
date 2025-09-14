
#include <utils/logger.h>
#include <commons/config.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/commons_structs.h>
#include <string.h>
#include <stdlib.h>

// --- Structs y Prototipos ---

static bool inicializar(worker_resources_t* res, int argc, char* argv[]);
static bool conectar_a_servidores(worker_resources_t* res);
static void realizar_handshake_worker(int socket, const char* worker_id, t_logger* logger);
//static void procesar_logica_cp1(worker_resources_t* res);
static void liberar_recursos(worker_resources_t* res);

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

    // En el futuro, aquí iría el bucle principal de procesamiento de queries.
    // Para el Checkpoint 1, la lógica es una secuencia simple.
    //procesar_logica_cp1(&resources);

    //pthread_t hilo_master, hilo_storage;

    //pthread_create(&hilo_master, NULL, (void*) atender_master, (void*) &resources);
    //pthread_create(&hilo_storage, NULL, (void*) atender_storage, (void*) &resources);

    //pthread_detach(hilo_master);
    //pthread_detach(hilo_storage);

    liberar_recursos(&resources);
    return EXIT_SUCCESS;
}

// --- Implementaciones ---

static bool inicializar(worker_resources_t* res, int argc, char* argv[]) {

    res->base.logger = logger_create("worker.log", "WORKER", true, LOG_LEVEL_INFO);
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
    autentificarse(res->storage_fd, MODULO_WORKER);

    loggear_info(res->base.logger, "## Conexión a Storage exitosa. IP: %s, Puerto: %s", ip_storage, puerto_storage);
    return true;
}

static bool conectar_a_servidores(worker_resources_t* res) {
    if (!conectar_a_master(res)) return false;
    if (!conectar_a_storage(res)) return false;
    return true;
}

static void realizar_handshake_worker(int socket, const char* worker_id, t_logger* logger) {
    // Crear buffer con tipo de módulo + worker ID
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
