#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/comunication/comunication.h>

// --- Constantes de Protocolo ---
#define PROTO_HANDSHAKE_QC "HANDSHAKE_QC"
#define PROTO_HANDSHAKE_OK "HANDSHAKE_OK"
#define PROTO_PATH_QUERY "PATH_QUERY:"
#define PROTO_PRIORIDAD "PRIORIDAD:"
#define PROTO_QC_READ "QC_READ:"
#define PROTO_QC_FIN "QC_FIN:"

// --- Prototipos de Funciones ---
static void enviar_mensaje_dinamico(int socket, const char* prefijo, const char* valor);
static void procesar_mensaje_master(const char* msg, t_log* logger, bool* finalizada);
static void procesar_lectura(const char* msg, t_log* logger);

// --- Main ---
int main(int argc, char* argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Uso: %s [archivo_config] [archivo_query] [prioridad]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char* path_config = argv[1];
    const char* path_query = argv[2];
    const char* prioridad = argv[3];

    t_log* logger = iniciar_logger("query_control.log", "QUERY_CONTROL", true, LOG_LEVEL_INFO);
    t_config* config = iniciar_config(path_config);

    if (!config) {
        log_error(logger, "No se pudo abrir el archivo de configuración en: %s", path_config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    const char* ip_master = obtener_valor_string_config(config, "IP_MASTER");
    const char* puerto_master = obtener_valor_string_config(config, "PUERTO_MASTER");

    int socket_master = crear_conexion(ip_master, puerto_master);
    if (socket_master < 0) {
        log_error(logger, "Fallo la conexión al Master (%s:%s)", ip_master, puerto_master);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    enviar_mensaje(PROTO_HANDSHAKE_QC, socket_master);
    char* respuesta = recibir_mensaje(socket_master);
    if (respuesta && strcmp(respuesta, PROTO_HANDSHAKE_OK) == 0) {
        log_info(logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);
    } else {
        log_error(logger, "Handshake con Master fallido. Respuesta recibida: %s", respuesta ? respuesta : "ninguna");
        free(respuesta);
        liberar_conexion(socket_master);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    free(respuesta);

    log_info(logger, "## Solicitud de ejecución de Query: %s, prioridad: %s", path_query, prioridad);
    enviar_mensaje_dinamico(socket_master, PROTO_PATH_QUERY, path_query);
    enviar_mensaje_dinamico(socket_master, PROTO_PRIORIDAD, prioridad);

    bool finalizada = false;
    while (!finalizada) {
        char* msg = recibir_mensaje(socket_master);
        if (!msg) {
            log_error(logger, "El Master se ha desconectado inesperadamente.");
            break;
        }
        procesar_mensaje_master(msg, logger, &finalizada);
        free(msg);
    }

    liberar_conexion(socket_master);
    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}

// --- Implementación de Funciones ---

static void enviar_mensaje_dinamico(int socket, const char* prefijo, const char* valor) {
    size_t prefijo_len = strlen(prefijo);
    size_t valor_len = strlen(valor);
    char* buffer_msg = malloc(prefijo_len + valor_len + 1);

    if (!buffer_msg) {
        perror("malloc failed");
        return;
    }

    memcpy(buffer_msg, prefijo, prefijo_len);
    memcpy(buffer_msg + prefijo_len, valor, valor_len);
    buffer_msg[prefijo_len + valor_len] = '\0';

    enviar_mensaje(buffer_msg, socket);
    free(buffer_msg);
}

static void procesar_mensaje_master(const char* msg, t_log* logger, bool* finalizada) {
    if (strncmp(msg, PROTO_QC_READ, strlen(PROTO_QC_READ)) == 0) {
        procesar_lectura(msg, logger);
    } else if (strncmp(msg, PROTO_QC_FIN, strlen(PROTO_QC_FIN)) == 0) {
        const char* motivo = msg + strlen(PROTO_QC_FIN);
        log_info(logger, "## Query Finalizada - %s", motivo);
        *finalizada = true;
    } else {
        log_warning(logger, "Se recibió un mensaje desconocido del Master: %s", msg);
    }
}

static void procesar_lectura(const char* msg, t_log* logger) {
    const char* data_inicio = msg + strlen(PROTO_QC_READ);
    const char* separador = strchr(data_inicio, ':');

    if (!separador) {
        log_warning(logger, "Formato de mensaje QC_READ inválido: %s", msg);
        return;
    }

    // Duplicamos las partes para no modificar el buffer original
    // y para poder loguearlas de forma segura.
    char* file_tag = strndup(data_inicio, separador - data_inicio);
    char* contenido = strdup(separador + 1);

    if (!file_tag || !contenido) {
        perror("strdup failed");
        free(file_tag);
        free(contenido);
        return;
    }

    log_info(logger, "## Lectura realizada: Archivo %s, contenido: %s", file_tag, contenido);

    free(file_tag);
    free(contenido);
}
