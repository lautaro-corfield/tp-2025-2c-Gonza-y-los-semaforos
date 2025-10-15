/*
 * Master – Punto de entrada del proceso
 * ------------------------------------------------------------
 * Responsabilidades del módulo:
 * - Cargar configuración y levantar el logger.
 * - Inicializar el estado global del Master (`master_t`).
 * - Crear un servidor TCP que acepta conexiones entrantes.
 * - Por cada conexión, crear un hilo que realiza el handshake
 *   y delega el manejo a los managers correspondientes:
 *     - QC (Query Controller): `atender_qc_manager`.
 *     - Worker: `atender_worker_manager`.
 *
 * Modelo de concurrencia:
 * - Un hilo principal acepta clientes en bucle infinito.
 * - Cada cliente se atiende en un hilo separado (detach), que
 *   transfiere el `fd` al manager adecuado y termina.
 * - El estado compartido `master_t` contiene listas y un mutex;
 *   los managers deben sincronizar el acceso a dicho estado.
 *
 * Protocolo de handshakes (utils/protocol.h):
 * - QC -> Master:        "HANDSHAKE_QC"
 * - Worker -> Master:    "HANDSHAKE_WORKER[:<id>]"
 * - Master -> QC/Worker: "HANDSHAKE_OK"
 *   Nota: el prefijo "HANDSHAKE_WORKER" tiene 16 caracteres; por eso
 *   se utiliza `strncmp(msg, PROTO_HANDSHAKE_WORKER, 16)` y, si hay un
 *   carácter ':' en `msg[16]`, el ID comienza en `msg + 17`.
 */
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

#include "asistants/qc_manager.h"
#include "asistants/qc_observer.h"
#include "asistants/worker_manager.h"

#include "schedule/planificador.h"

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
    master = master_create(config_get_string_value(config, KEY_ALGORITMO_PLANIFICACION));
    if (!master) {
        logger_destroy(logger);
        config_destroy(config);
        return 3;
    }

    pthread_t planificador;
    pthread_create(&planificador, NULL, planificador, NULL);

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
        }

        //thread_args_t* args = create_thread_args(client_fd, cliente);
        
        switch (cliente->modulo){
            case MODULO_QC:
                
                //Recuperamos argumentos del QC
                char* path_query = buffer_read_string(cliente->payload);
                int prioridad = buffer_read_int32(cliente->payload);

                qc_t * qc = master_new_query(path_query, prioridad, client_fd);

                // Cramos un hilo para escuchar desconexion del QC
                pthread_t thread;
                pthread_create(&thread, NULL, qc_observer, qc);
                pthread_detach(thread);

                // Enviamos el OK al QC
                t_buffer* buffer = buffer_create(0);
                t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
                send_package(*client_fd, paquete_handshake_ok);
                destroy_package(paquete_handshake_ok);

                loggear_info(logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %d - Id asignado: %d. Nivel multiprocesamiento %d",path_query, prioridad, qc->id, master_nivel_multiprogramacion());
                free(path_query);

                break;
                
            case MODULO_WORKER:
                //Recuperamos argumentos del Worker
                int worker_id = buffer_read_int32(cliente->payload);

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
                
                loggear_info(logger, "## Se conecta el Worker %d (fd: %d) - Cantidad total de Workers: %d", worker->id, worker->fd, master_worker_count()); 

                break;

            case MODULO_WORKER_INTERRUPT:
                //Recuperamos argumentos del Worker
                int worker_id = buffer_read_int32(cliente->payload);
                
                worker_t * worker = master_find_worker_by_id(worker_id);
                worker->fd_interruptor = client_fd;
                
                // Enviamos el OK al Worker
                t_buffer* buffer = buffer_create(0);
                t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
                send_package(*client_fd, paquete_handshake_ok);
                destroy_package(paquete_handshake_ok);

                loggear_info(logger, "Se conecta el puerto Interrupt del Worker %d (fd: %d).", worker->id, worker->fd); 
                
                // Habilitamos al Worker Manager a empezar a atender al Worker.
                sem_post(worker->inicializado);
                
                break;

            default:
            
                t_buffer* buffer = buffer_create(0);
                t_package* paquete_handshake_ok = create_package(AUTHENTICATION_ERROR, buffer);
                send_package(*client_fd, paquete_handshake_ok);
                destroy_package(paquete_handshake_ok);

                close(*client_fd);
                free(client_fd);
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
