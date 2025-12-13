
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <utils/logger.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/comunication/comunication.h>

#include <commons/config.h>

#include "master.h"
#include "utils/thread_args.h"

#include "structs/worker_struct.h"
#include "structs/qc_struct.h"

#include "asistants/worker_manager.h"
#include "asistants/qc_manager.h"

// GLOBALS
t_logger* logger;
master_t* master; // MASTER vive como var global
t_config* config;

/*
 * main
 * ------------------------------------------------------------
 * Flujo de arranque:
 * 1) Carga configuración desde `src/.config` y obtiene `PUERTO_ESCUCHA`.
 * 2) Crea el logger del proceso.
 * 3) Inicializa la estructura `master_t` (listas, mutex, etc.).
 * 4) Inicia el servidor en el puerto configurado.
 * 5) Entra en un bucle infinito aceptando clientes y spawneando hilos.
 *
 * Códigos de salida:
 *  - 1: no se pudo abrir la configuración.
 *  - 2: no se pudo crear el logger.
 *  - 3: no se pudo crear la estructura master.
 *  - 4: no se pudo iniciar el servidor de escucha.
 */
int main(int argc, char* argv[]) {
    /* 1) Configuración */
    if (argc != 2) {
        fprintf(stderr, "Cantidad erronea de parametros \n");
        return 1;
    }

    config = config_create(argv[1]);
    if (!config || argc == 0) {
        fprintf(stderr, "No se pudo abrir de configuración de Master\n");
        return 1;
    }

    char* puerto_escucha = config_get_string_value(config, KEY_PUERTO_ESCUCHA);

    /* 2) Logger */
    t_log_level level = log_level_from_string(config_get_string_value(config, KEY_LOG_LEVEL));
    logger = logger_create("master.log", "MASTER", true, level);
    if (!logger) {
        config_destroy(config);
        return 2;
    }

    /* 3) Estado global del Master */
    master = master_create(config_get_string_value(config, KEY_ALGORITMO_PLANIFICACION), config_get_int_value(config, KEY_TIEMPO_AGING));
    if (!master) {
        logger_destroy(logger);
        config_destroy(config);
        return 3;
    }

    /* 4) Servidor de escucha (bind/listen en `puerto_escucha`). */
    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        loggear_error(logger, "No se pudo iniciar el servidor en puerto %s", puerto_escucha);
        //master_destroy();
        logger_destroy(logger);
        config_destroy(config);
        return 4;
    }
    loggear_info(logger, "Master escuchando en puerto %s", puerto_escucha);

    /* 5) Bucle de aceptación: un hilo por conexión entrante. */
    while (1) {
        int* client_fd = malloc(sizeof(int)); 
        *client_fd = esperar_cliente(server_fd); // Operacion BLOQUEANTE
        
        if (client_fd < 0) {
            loggear_error(logger, "Error al aceptar cliente");
            free(client_fd);
            continue;
        }

        t_nuevo_cliente* cliente = esperar_handshake(*client_fd);
        
        if (cliente == NULL) {
            loggear_warning(logger, "Cliente desconocido intentó conectarse. Cerrando conexión.");
            
            // Avisamos al cliente que hubo un error en el handshake
            t_buffer* buffer = buffer_create(0);
            t_package* paquete_handshake_error = create_package(AUTHENTICATION_ERROR, buffer);
            send_package(*client_fd, paquete_handshake_error);
            destroy_package(paquete_handshake_error);

            liberar_conexion(*client_fd);
            free(client_fd);
            continue;
        }else{
            loggear_warning(logger, "Cliente conectado, modulo %d", cliente->modulo);
        }
        
        switch (cliente->modulo){
            case MODULO_QC:{
                //Recuperamos argumentos del QC
                char* path_query = buffer_read_string(cliente->payload);
                int prioridad = buffer_read_int32(cliente->payload);
    
                qc_t * qc = qc_create(client_fd, path_query, prioridad);
                free(path_query);
    
                pthread_t thread;
                pthread_create(&thread, NULL, atender_qc, qc);
                pthread_detach(thread);
                eliminar_nuevo_cliente(cliente);
    
                break;
            }
                            
            case MODULO_WORKER:{
                //Recuperamos argumentos del Worker
                int worker_id = buffer_read_int32(cliente->payload);
                loggear_warning(logger, "Se conecto el worker %d ", worker_id);
                worker_t * worker = worker_create(worker_id, client_fd);

                // Creamos un hilo para atender al Worker
                pthread_t thread;
                pthread_create(&thread, NULL, atender_worker, worker);
                pthread_detach(thread);

                // Enviamos el OK al Worker
                t_buffer* buffer = buffer_create(0);
                t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
                send_package(*client_fd, paquete_handshake_ok);
                destroy_package(paquete_handshake_ok);
                eliminar_nuevo_cliente(cliente);
                
                break;
            }

            case MODULO_WORKER_INTERRUPT:{

                //Recuperamos argumentos del Worker
                int worker_id = buffer_read_int32(cliente->payload);
                
                // Enviamos el OK al Worker
                t_buffer* buffer = buffer_create(0);
                t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
                send_package(*client_fd, paquete_handshake_ok);
                destroy_package(paquete_handshake_ok);

                worker_t * worker = master_get_pending_worker(worker_id);
                worker->fd_interruptor = client_fd;
                
                loggear_info(logger, "Se conecta el puerto Interrupt del Worker %d (fd: %d).", worker->id, *(worker->fd_interruptor)); 
                
                master_register_worker(worker);
                eliminar_nuevo_cliente(cliente);
                
                break;
            }

            default:
            
                t_buffer* buffer = buffer_create(0);
                t_package* paquete_handshake_ok = create_package(AUTHENTICATION_ERROR, buffer);
                send_package(*client_fd, paquete_handshake_ok);
                destroy_package(paquete_handshake_ok);

                close(*client_fd);
                free(client_fd);
                eliminar_nuevo_cliente(cliente);
                loggear_warning(logger, "Cliente desconocido intentó conectarse. Cerrando conexión.");
                break;
        }
    }

    liberar_conexion(server_fd);
    master_destroy();
    logger_destroy(logger);
    config_destroy(config);
    
    return 0;
}
