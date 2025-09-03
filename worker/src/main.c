#include <utils/hello.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/comunication/comunication.h>
#include <commons/log.h>
#include <string.h>
#include <stdlib.h>

// --- Structs y Prototipos ---

typedef struct {
    t_log* logger;
    t_config* config;
    int master_fd;
    int storage_fd;
    const char* worker_id;
} worker_resources_t;

static bool inicializar(worker_resources_t* res, int argc, char* argv[]);
static bool conectar_a_servidores(worker_resources_t* res);
static void procesar_logica_cp1(worker_resources_t* res);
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
    procesar_logica_cp1(&resources);

    liberar_recursos(&resources);
    return EXIT_SUCCESS;
}

// --- Implementaciones ---

static bool inicializar(worker_resources_t* res, int argc, char* argv[]) {
    saludar("worker");
    res->logger = iniciar_logger("worker.log", "WORKER", true, LOG_LEVEL_INFO);
    res->config = iniciar_config("src/.config");
    res->master_fd = -1;
    res->storage_fd = -1;
    res->worker_id = (argc > 1) ? argv[1] : "0";

    if (!res->config) {
        log_error(res->logger, "No se pudo abrir src/.config del Worker");
        return false;
    }
    return true;
}

static bool conectar_a_master(worker_resources_t* res) {
    char* ip_master = obtener_valor_string_config(res->config, "IP_MASTER");
    char* puerto_master = obtener_valor_string_config(res->config, "PUERTO_MASTER");

    res->master_fd = crear_conexion(ip_master, puerto_master);
    if (res->master_fd < 0) {
        log_error(res->logger, "No se pudo conectar al Master %s:%s", ip_master, puerto_master);
        return false;
    }

    char hs_buf[64];
    snprintf(hs_buf, sizeof(hs_buf), "HANDSHAKE_WORKER:%s", res->worker_id);
    enviar_mensaje(hs_buf, res->master_fd);

    char* hs_resp = recibir_mensaje(res->master_fd);
    if (!hs_resp || strcmp(hs_resp, "HANDSHAKE_OK") != 0) {
        log_error(res->logger, "Handshake con Master falló.");
        free(hs_resp);
        return false;
    }

    log_info(res->logger, "Conectado al Master %s:%s", ip_master, puerto_master);
    free(hs_resp);
    return true;
}

static bool conectar_a_storage(worker_resources_t* res) {
    char* ip_storage = obtener_valor_string_config(res->config, "IP_STORAGE");
    char* puerto_storage = obtener_valor_string_config(res->config, "PUERTO_STORAGE");

    res->storage_fd = crear_conexion(ip_storage, puerto_storage);
    if (res->storage_fd < 0) {
        log_error(res->logger, "No se pudo conectar a Storage %s:%s", ip_storage, puerto_storage);
        return false;
    }
    log_info(res->logger, "Conectado a Storage %s:%s", ip_storage, puerto_storage);
    return true;
}

static bool conectar_a_servidores(worker_resources_t* res) {
    if (!conectar_a_master(res)) return false;
    if (!conectar_a_storage(res)) return false;
    return true;
}

static void procesar_logica_cp1(worker_resources_t* res) {
    // 1. Recibir Query del Master
    int query_id = -1;
    char* msg = recibir_mensaje(res->master_fd);
    if (msg && strncmp(msg, "QUERY_ID:", 9) == 0) {
        query_id = atoi(msg + 9);
    }
    free(msg);

    char* path_query = NULL;
    msg = recibir_mensaje(res->master_fd);
    if (msg && strncmp(msg, "PATH_QUERY:", 11) == 0) {
        path_query = strdup(msg + 11);
        log_info(res->logger, "## Query %d: Se recibe la Query. El path de operaciones es: %s", query_id, path_query);
    } else {
        log_warning(res->logger, "No se recibió PATH_QUERY desde Master");
    }
    free(msg);
    free(path_query);

    // 2. Pedir info a Storage
    enviar_mensaje("GET_BLOCK_SIZE", res->storage_fd);
    char* block_size_msg = recibir_mensaje(res->storage_fd);
    if (block_size_msg && strncmp(block_size_msg, "BLOCK_SIZE:", 11) == 0) {
        int block_size = atoi(block_size_msg + 11);
        log_info(res->logger, "Tamaño de bloque informado por Storage: %d", block_size);
    } else {
        log_warning(res->logger, "Respuesta inválida de Storage al GET_BLOCK_SIZE");
    }
    free(block_size_msg);

    // 3. Simular trabajo y finalizar
    if (query_id >= 0) {
        const char* file_tag = "demo.txt:tag1";
        const char* contenido = "contenido_demo";
        char read_buf[1024];
        snprintf(read_buf, sizeof(read_buf), "READ:%d:%s:%s", query_id, file_tag, contenido);
        enviar_mensaje(read_buf, res->master_fd);

        char fin_buf[128];
        snprintf(fin_buf, sizeof(fin_buf), "FIN:%d:%s", query_id, "OK");
        enviar_mensaje(fin_buf, res->master_fd);
    }
}

static void liberar_recursos(worker_resources_t* res) {
    liberar_conexion(res->master_fd);
    liberar_conexion(res->storage_fd);
    if (res->config) config_destroy(res->config);
    if (res->logger) log_destroy(res->logger);
}
