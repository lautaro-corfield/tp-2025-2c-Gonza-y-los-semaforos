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
#include "master.h"
#include "thread_args.h"
#include "qc_manager.h"
#include "worker_manager.h"


t_log* logger;
master_t* master; // MASTER vive como var global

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
    t_config* config = iniciar_config("src/.config");
    if (!config) {
        fprintf(stderr, "No se pudo abrir src/.config del Master\n");
        return 1;
    }

    char* puerto_escucha = obtener_valor_string_config(config, KEY_PUERTO_ESCUCHA);

    /* 2) Logger */
    t_log* logger = iniciar_logger("master.log", "MASTER", true, LOG_LEVEL_INFO);
    if (!logger) {
        config_destroy(config);
        return 2;
    }

    /* 3) Estado global del Master */
    master = master_create(logger);
    if (!master) {
        log_destroy(logger);
        config_destroy(config);
        return 3;
    }

    /* 4) Servidor de escucha (bind/listen en `puerto_escucha`). */
    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        log_error(logger, "No se pudo iniciar el servidor en puerto %s", puerto_escucha);
        master_destroy(master);
        log_destroy(logger);
        config_destroy(config);
        return 4;
    }
    log_info(logger, "Master escuchando en puerto %s", puerto_escucha);

    /* 5) Bucle de aceptación: un hilo por conexión entrante. */
    while (1) {
        int* client_fd = malloc(sizeof(int)); 
        client_fd = esperar_cliente(server_fd); // Operacion BLOQUEANTE
        
        if (client_fd < 0) {
            log_error(logger, "Error al aceptar cliente");
            free(client_fd);
            continue;
        }

        thread_args_t* args = malloc(sizeof(thread_args_t));
        args->master = master;
        args->client_fd = client_fd;

        // Si se quisiese recibir parametros junto al tipo de cliente se deveria retornar una estructura tipo:
        /**
         * typedef struct {
         *   t_modulo modulo;
         *   buffer_t* payload; // NULL si no hay payload
         * } cliente_info_t;
         */
        t_modulo modulo = obtener_tipo_cliente_conectado(client_fd);
        
        pthread_t thread;

        switch (modulo)
        {
        case MODULO_QC:
            log_info(logger, "QC conectada (fd=%d)", client_fd);
            pthread_create(&thread, NULL, atender_qc_manager, args);
            pthread_detach(thread); /* No bloqueamos al hilo principal con join. */
            break;
    
        case MODULO_WORKER:
            log_info(logger, "Worker conectado (fd=%d)",client_fd);
            pthread_create(&thread, NULL, atender_worker_manager, args);
            pthread_detach(thread); /* No bloqueamos al hilo principal con join. */
            break;

        default:
            log_warning(logger, "Cliente desconocido intentó conectarse. Cerrando conexión.");
            liberar_conexion(client_fd);
            free(args);
            break;

        }
    }

    liberar_conexion(server_fd);
    master_destroy(master);
    log_destroy(logger);
    config_destroy(config);
    return 0;
}
