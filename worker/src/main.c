#include <utils/hello.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/comunication/comunication.h>
#include <commons/log.h>
#include <string.h>

static void finalizar();

int main(int argc, char* argv[]) {
    t_log* logger = iniciar_logger("worker.log", "WORKER", true, LOG_LEVEL_INFO);
    saludar("worker");

    // Configuración
    t_config* config = iniciar_config("src/.config");
    if (!config) {
        fprintf(stderr, "No se pudo abrir src/.config del Worker\n");
        return 1;
    }

    char* ip_master = obtener_valor_string_config(config, "IP_MASTER");
    char* puerto_master = obtener_valor_string_config(config, "PUERTO_MASTER");
    char* ip_storage = obtener_valor_string_config(config, "IP_STORAGE");
    char* puerto_storage = obtener_valor_string_config(config, "PUERTO_STORAGE");

    // Conexión al Master
    int master_fd = crear_conexion(ip_master, puerto_master);
    if (master_fd < 0) {
        log_error(logger, "No se pudo conectar al Master %s:%s", ip_master, puerto_master);
        config_destroy(config);
        return 2;
    }
    // Tomar Worker ID por argv o usar "0"
    const char* worker_id = (argc > 1) ? argv[1] : "0";
    char hs_buf[64];
    snprintf(hs_buf, sizeof(hs_buf), "HANDSHAKE_WORKER:%s", worker_id);
    enviar_mensaje(hs_buf, master_fd);
    char* hs_resp = recibir_mensaje(master_fd);
    if (hs_resp && strcmp(hs_resp, "HANDSHAKE_OK") == 0) {
        log_info(logger, "Conectado al Master %s:%s", ip_master, puerto_master);
    }
    free(hs_resp);

    // Recibir QUERY_ID y PATH_QUERY desde el Master
    int query_id = -1;
    char* msg = recibir_mensaje(master_fd);
    if (msg && strncmp(msg, "QUERY_ID:", 9) == 0) {
        query_id = atoi(msg + 9);
    }
    free(msg);
    msg = recibir_mensaje(master_fd);
    char* path_query = NULL;
    if (msg && strncmp(msg, "PATH_QUERY:", 11) == 0) {
        path_query = msg + 11;
        log_info(logger, "## Query %d: Se recibe la Query. El path de operaciones es: %s", query_id, path_query);
    } else {
        log_warning(logger, "No se recibió PATH_QUERY desde Master");
    }
    free(msg);

    // Simular una lectura y notificar al Master
    if (query_id >= 0) {
        const char* file_tag = "demo.txt:tag1";
        const char* contenido = "contenido_demo";
        char read_buf[1024];
        snprintf(read_buf, sizeof(read_buf), "READ:%d:%s:%s", query_id, file_tag, contenido);
        enviar_mensaje(read_buf, master_fd);
    }

    // Simular finalización y notificar al Master
    if (query_id >= 0) {
        char fin_buf[128];
        snprintf(fin_buf, sizeof(fin_buf), "FIN:%d:%s", query_id, "OK");
        enviar_mensaje(fin_buf, master_fd);
    }
    liberar_conexion(master_fd);

    // Conexión a Storage para solicitar tamaño de bloque
    int storage_fd = crear_conexion(ip_storage, puerto_storage);
    if (storage_fd < 0) {
        log_error(logger, "No se pudo conectar a Storage %s:%s", ip_storage, puerto_storage);
        config_destroy(config);
        return 3;
    }
    enviar_mensaje("GET_BLOCK_SIZE", storage_fd);
    char* block_size_msg = recibir_mensaje(storage_fd);
    if (block_size_msg && strncmp(block_size_msg, "BLOCK_SIZE:", 11) == 0) {
        int block_size = atoi(block_size_msg + 11);
        log_info(logger, "Tamaño de bloque informado por Storage: %d", block_size);
    } else {
        log_warning(logger, "Respuesta inválida de Storage al GET_BLOCK_SIZE");
    }
    free(block_size_msg);
    liberar_conexion(storage_fd);

    config_destroy(config);
    finalizar();
    return 0;
}

static void finalizar(){
}
