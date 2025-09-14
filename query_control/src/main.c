#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <utils/logger.h>
#include <utils/comunication/comunication.h>
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/commons_structs.h>

#include <commons/config.h>


// Constantes y helpers movidos a utils/protocol.h

// --- Prototipos de Funciones ---

static bool inicializar(qc_resources_t* res, char* path_config);
static bool conectar(qc_resources_t* res);
static void enviar_handshake_y_query(int socket, char* path_query, int prioridad, t_logger* logger);
static void procesar_respuestas_del_master(int socket, t_logger* logger);
static void terminar_programa(qc_resources_t* res);

// --- Main ---
int main(int argc, char* argv[]) {
    if (argc != 4) {
        //fprintf(stderr, "Uso: %s [archivo_config] [archivo_query] [prioridad]\n", argv[0]);
        abort();
    }

    qc_resources_t resources = {0};

    if (!inicializar(&resources, argv[1])) {
        terminar_programa(&resources);
        abort();
    }

    if (!conectar(&resources)) {
        terminar_programa(&resources);
        abort();
    }

    enviar_handshake_y_query(resources.socket_master, argv[2], atoi(argv[3]), resources.base.logger);
    // Para el checkpoint 1, no se procesa una respuesta compleja.
    // procesar_respuestas_del_master(resources.socket_master, resources.base.logger);

    terminar_programa(&resources);
    return EXIT_SUCCESS;
}

// --- Implementación de Funciones ---

static bool inicializar(qc_resources_t* res, char* path_config) {
    res->base.logger = logger_create("query_control.log", "QUERY_CONTROL", true, LOG_LEVEL_INFO);
    res->base.config = config_create(path_config);

    if (!res->base.config) {
        loggear_error(res->base.logger, "No se pudo abrir el archivo de configuración en: %s", path_config);
        return false;
    }
    return true;
}

static bool conectar(qc_resources_t* res) {
    const char* ip_master = config_get_string_value(res->base.config, KEY_IP_MASTER);
    const char* puerto_master = config_get_string_value(res->base.config, KEY_PUERTO_MASTER);

    res->socket_master = crear_conexion(ip_master, puerto_master);
    if (res->socket_master < 0) {
        loggear_error(res->base.logger, "Fallo la conexión al Master (%s:%s)", ip_master, puerto_master);
        return false;
    }

    loggear_info(res->base.logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);

    return true;
}

static void enviar_handshake_y_query(int socket, char* path_query, int prioridad, t_logger* logger) {
    loggear_info(logger, "## Solicitud de ejecución de Query: %s, prioridad: %d", path_query, prioridad);

    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_QC;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    buffer_add_string(buffer, path_query);
    buffer_add_int32(buffer, prioridad);

    t_package * paquete = create_package(HANDSHAKE, buffer);

    send_package(socket, paquete);
    destroy_package(paquete);
    loggear_info(logger, "Handshake y Query enviados al Master.");
}

static void procesar_respuestas_del_master(int socket, t_logger* logger) {
    // Para el checkpoint 1, el master no envía respuestas complejas.
    // Se podría esperar un único paquete de confirmación/error si se quisiera.
    t_package* paquete = recv_package(socket);
    if (paquete == NULL) {
        loggear_error(logger, "El Master se ha desconectado inesperadamente.");
    } else {
        loggear_info(logger, "Respuesta recibida del master con opcode %d", paquete->opcode);
        destroy_package(paquete);
    }
}

static void terminar_programa(qc_resources_t* res) {
    if (res->socket_master > 0) liberar_conexion(res->socket_master);
    if (res->base.config) config_destroy(res->base.config);
    if (res->base.logger) logger_destroy(res->base.logger);
}
