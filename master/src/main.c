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
#include "qc_manager.h"
#include "worker_manager.h"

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
    logger = logger_create("master.log", "MASTER", true, LOG_LEVEL_INFO);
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

    /* 4) Servidor de escucha (bind/listen en `puerto_escucha`). */
    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        loggear_error(logger, "No se pudo iniciar el servidor en puerto %s", puerto_escucha);
        master_destroy();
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
            liberar_conexion(*client_fd);
            free(client_fd);
            continue;
        }

        thread_args_t* args = create_thread_args(client_fd, cliente);
        
        switch (cliente->modulo){
            case MODULO_QC:
                atender_qc_manager(args);
                break;
                
            case MODULO_WORKER:
                worker_t * worker = master_find_worker_by_fd(*client_fd);

                if (worker == NULL){
                    worker_t new_worker = malloc(sizeof(worker_t));
                    new_worker->fd = cliente->payload->fd;
                    new_worker->id = cliente->payload->id;
                    new_worker->state = WORKER_STATE_FREE;
                    new_worker->current_qid = -1; // Como no tiene query asignado, le pongo -1.
                    new_worker->last_activity = time(NULL); // last_activity no se si es necesario.
                    new_worker->preempt_ctx = init_preemption_context(); // preempt no se si es necesario.

                    master_register_worker(new_worker); //Agrego ese worker a la lista de workers
                    
                    loggear_info(logger, "## Se conecta el Worker %s (FD: %d) - Total: %d - Pendiente de interrupt", new_worker->id, new_worker->fd, master_worker_count()); 
                    
                    pthread_mutex_init(&new_worker->inicializado, NULL);

                    pthread_t thread;
                    pthread_create(&thread, NULL, atender_worker, args);
                    pthread_detach(thread);
                }else{ 
                    //finalizar_ejecucion de worker me mandaria aca el pc hasta donde ejecuto.
                    worker->pc = buffer_read_int32(cliente->payload);
                }

                break;

            case MODULO_WORKER_INTERRUPT:
                worker_t * worker = master_find_worker_by_fd(*client_fd);
                
       			worker->fd_innterrupt = buffer_read_int32(cliente->payload); //Hay que utilizar alguna f de lectura de buffer ??
                pthread_mutex_unlock(&worker->inicializado);
                break;
            default:
                loggear_warning(logger, "Cliente desconocido intentó conectarse. Cerrando conexión.");
                destroy_thread_args(args);
                break;
        }
    }

    liberar_conexion(server_fd);
    master_destroy();
    logger_destroy(logger);
    config_destroy(config);
    
    return 0;
}
