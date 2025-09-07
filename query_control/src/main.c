#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/commons_structs.h>

// Constantes y helpers movidos a utils/protocol.h

// --- Prototipos de Funciones ---

static bool inicializar(qc_resources_t* res, const char* path_config);
static bool conectar_y_handshake(qc_resources_t* res);
static void enviar_datos_query(int socket, const char* path_query, const char* prioridad, t_log* logger);
static void procesar_respuestas_del_master(int socket, t_log* logger);
static void terminar_programa(qc_resources_t* res);

// --- Main ---
int main(int argc, char* argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Uso: %s [archivo_config] [archivo_query] [prioridad]\n", argv[0]);
        abort();
    }

    qc_resources_t resources = {0};

    if (!inicializar(&resources, argv[1])) {
        terminar_programa(&resources);
        abort();
    }

    if (!conectar_y_handshake(&resources)) {
        terminar_programa(&resources);
        abort();
    }

    enviar_datos_query(resources.socket_master, argv[2], argv[3], resources.base.logger);
    procesar_respuestas_del_master(resources.socket_master, resources.base.logger);

    terminar_programa(&resources);
    return EXIT_SUCCESS;
}

// --- Implementación de Funciones ---

static bool inicializar(qc_resources_t* res, const char* path_config) {
    res->base.logger = iniciar_logger("query_control.log", "QUERY_CONTROL", true, LOG_LEVEL_INFO);
    res->base.config = iniciar_config(path_config);

    if (!res->base.config) {
        log_error(res->base.logger, "No se pudo abrir el archivo de configuración en: %s", path_config);
        return false;
    }
    return true;
}

static bool conectar_y_handshake(qc_resources_t* res) {
    const char* ip_master = obtener_valor_string_config(res->base.config, KEY_IP_MASTER);
    const char* puerto_master = obtener_valor_string_config(res->base.config, KEY_PUERTO_MASTER);

    res->socket_master = crear_conexion(ip_master, puerto_master);
    if (res->socket_master < 0) {
        log_error(res->base.logger, "Fallo la conexión al Master (%s:%s)", ip_master, puerto_master);
        return false;
    }

    enviar_mensaje(PROTO_HANDSHAKE_QC, res->socket_master);
    char* respuesta = recibir_mensaje(res->socket_master);
    if (!respuesta || strcmp(respuesta, PROTO_HANDSHAKE_OK) != 0) {
        log_error(res->base.logger, "Handshake con Master fallido. Respuesta recibida: %s", respuesta ? respuesta : "ninguna");
        free(respuesta);
        return false;
    }

    log_info(res->base.logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);
    free(respuesta);
    return true;
}

static void enviar_datos_query(int socket, const char* path_query, const char* prioridad, t_log* logger) {
    char buffer_msg[1024]; // Buffer para construir mensajes

    log_info(logger, "## Solicitud de ejecución de Query: %s, prioridad: %s", path_query, prioridad);

    snprintf(buffer_msg, sizeof(buffer_msg), "%s%s%s%s", PROTO_PATH_QUERY, path_query, PROTO_PRIORIDAD, prioridad);
    enviar_mensaje(buffer_msg, socket);
}

static void procesar_mensaje_master(const char* msg, t_log* logger, bool* finalizada) {
    if (proto_payload_if_prefixed(msg, PROTO_QC_READ)) {
        const char* data_inicio = msg + strlen(PROTO_QC_READ);
        const char* separador = strchr(data_inicio, ':');
        if (separador) {
            char* file_tag = strndup(data_inicio, separador - data_inicio);
            char* contenido = strdup(separador + 1);
            log_info(logger, "## Lectura realizada: Archivo %s, contenido: %s", file_tag, contenido);
            free(file_tag);
            free(contenido);
        } else {
            log_warning(logger, "Formato de mensaje QC_READ inválido: %s", msg);
        }
    } else if (proto_payload_if_prefixed(msg, PROTO_QC_FIN)) {
        const char* motivo = msg + strlen(PROTO_QC_FIN);
        log_info(logger, "## Query Finalizada - %s", motivo);
        *finalizada = true;
    } else {
        log_warning(logger, "Se recibió un mensaje desconocido del Master: %s", msg);
    }
}

static void procesar_respuestas_del_master(int socket, t_log* logger) {
    bool finalizada = false;
    while (!finalizada) {
        char* msg = recibir_mensaje(socket);
        if (!msg) {
            log_error(logger, "El Master se ha desconectado inesperadamente.");
            break;
        }
        procesar_mensaje_master(msg, logger, &finalizada);
        free(msg);
    }
}

static void terminar_programa(qc_resources_t* res) {
    if (res->socket_master > 0) liberar_conexion(res->socket_master);
    if (res->base.config) config_destroy(res->base.config);
    if (res->base.logger) log_destroy(res->base.logger);
}
