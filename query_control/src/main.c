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
#include <commons/string.h>

// Constantes y helpers movidos a utils/protocol.h

// --- Prototipos de Funciones ---

static void init(int argc, char* argv[]);
bool handshake(int socket);

// Variables Globales
/**
 * Variables globales
 * socket_master: Socket de conexión con el Master
 * logger: Logger para registrar eventos y errores
 * config: Configuración cargada desde el archivo de configuración
 * 
 * Si se levantan hilos deberán de requerirlos/definilos mediante
 * extern <tipo> <nombre>;
 */

t_log* logger;
t_config* config;
int socket_master;
char* path_query;
int prioridad;

// --- Main ---
int main(int argc, char* argv[]) {

    init(argc, argv);

    bool respuesta = handshake(socket_master);

    if (!respuesta) {
        log_destroy(logger);
        config_destroy(config);
        close(socket_master);
        return EXIT_FAILURE;
    }

    log_info(logger,"## Solicitud de ejecución de Query: %s, prioridad: %d", path_query, prioridad);

    bool ejecutar = true;
    while(ejecutar){

        t_package* paquete = recv_package(socket_master);

        if (paquete == NULL) {
            log_info(logger, "El Master se ha desconectado. Saliendo...");
            break;
        }

        switch (paquete->opcode) {
            case QUERY_READ:
                char* file_tag = buffer_read_string(paquete->buffer);
                char* lectura = buffer_read_string(paquete->buffer);
                log_info(logger, "## Lectura realizada: File <%s>, contenido: %s", file_tag, lectura);
                free(lectura);
                free(file_tag);
                break;

            case END_QUERY:
                char * motivo = buffer_read_string(paquete->buffer);
                log_error(logger, "## Query Finalizada - %s", motivo);
                free(motivo);
                ejecutar = false;
                break;


            default:
                log_warning(logger, "Operación desconocida recibida del Master. Terminado ejecución.");
                ejecutar = false;
                break;
        }

        destroy_package(paquete);
    }
    
    log_destroy(logger);
    config_destroy(config);
    close(socket_master);
    return EXIT_SUCCESS;
}

// --- Implementación de Funciones ---

void init(int argc, char* argv[]){

    if (argc != 4) {
        printf("Cantidad de argumentos incorrecta: %d\n", argc);
        printf("Se esperaba: %s [archivo_config] [archivo_query] [prioridad]\n", argv[0]);
        abort();
    }

    config = config_create(argv[1]);

    if (config == NULL) {
        printf("No se pudo abrir el archivo de configuración en: %s\n", argv[1]);
        abort();
    }

    path_query = argv[2];
    prioridad = atoi(argv[3]);
    
    char* ip_master = config_get_string_value(config, KEY_IP_MASTER);
    char* puerto_master = config_get_string_value(config, KEY_PUERTO_MASTER);

    t_log_level log_level = log_level_from_string(config_get_string_value(config, KEY_LOG_LEVEL));
    logger = log_create("QC.log", "QUERY_CONTROL", true, log_level);

    if (logger == NULL) {
        printf("No se pudo crear el logger\n");
        config_destroy(config);
        abort();
    }
    
    socket_master = crear_conexion(ip_master, puerto_master);

    if (socket_master <= 0)
    {
        log_info(logger, "No se pudo conectar al Master en %s:%s", ip_master, puerto_master);
        config_destroy(config);
        log_destroy(logger);
        abort();
    }

    log_info(logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);
}


bool handshake(int socket){
    t_buffer* args = buffer_create(0);
    buffer_add_int32(args, MODULO_QC);
    buffer_add_string(args, path_query);
    buffer_add_int32(args, prioridad);


    t_package* paquete_handshake = create_package(HANDSHAKE, args);
    int send = send_package(socket_master, paquete_handshake);
    destroy_package(paquete_handshake);

    if (send <= 0) {
        log_error(logger, "Error al enviar el handshake al Master");
        return false;
    }
    
    t_package* paquete_respuesta = recv_package(socket_master);

    if (paquete_respuesta == NULL ) {
        log_error(logger, "No se recibió respuesta del Master al handshake");
        return false;
    }

    if(paquete_respuesta->opcode != HANDSHAKE_OK){
        log_error(logger, "Error Handshake rechazado por el Master");
        return false;
    }
    
    destroy_package(paquete_respuesta);
    log_info(logger, "Handshake aceptado por el Master");

    return true;
}

