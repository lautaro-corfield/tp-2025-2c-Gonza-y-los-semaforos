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
#include <utils/hello.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/comunication/comunication.h>
#include "master.h"
#include "qc_manager.h"
#include "worker_manager.h"

/* Datos que se pasan al hilo que atiende cada nueva conexión. */
typedef struct {
    master_t* master;  /* Puntero al estado global del Master (compartido). */
    int client_fd;     /* Descriptor de socket del cliente aceptado.       */
} thread_args_t;

static void* atender_conexion(void* arg);

/* Helpers para modularizar el manejo de handshakes */
typedef enum {
    HS_DESCONOCIDO = 0,
    HS_QC,
    HS_WORKER
} handshake_kind_t;

static handshake_kind_t handshake_clasificar(const char* msg);
static char* worker_extraer_id(const char* msg);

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

    /* Mensaje de bienvenida (útil para sanidad del binario). */
    saludar("master");

    /* 3) Estado global del Master */
    master_t* master = master_create(logger);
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
        int client_fd = esperar_cliente(server_fd);
        if (client_fd < 0) continue;

        thread_args_t* args = malloc(sizeof(thread_args_t));
        args->master = master;
        args->client_fd = client_fd;

        pthread_t thread;
        pthread_create(&thread, NULL, atender_conexion, args);
        pthread_detach(thread); /* No bloqueamos al hilo principal con join. */
    }

    liberar_conexion(server_fd);
    master_destroy(master);
    log_destroy(logger);
    config_destroy(config);
    return 0;
}

/*
 * atender_conexion
 * ------------------------------------------------------------
 * - Recibe el primer mensaje del cliente (handshake).
 * - Si es QC: responde HANDSHAKE_OK y delega a `atender_qc_manager`.
 * - Si es Worker: extrae opcionalmente el ID, responde HANDSHAKE_OK y
 *   delega a `atender_worker_manager`.
 * - Si el handshake es inválido o la conexión se cae, cierra el socket.
 *
 * Notas:
 * - La función corre en su propio hilo y finaliza luego de delegar.
 * - La propiedad del `fd` pasa al manager correspondiente en los casos válidos.
 */
static void* atender_conexion(void* arg) {
    thread_args_t* args = (thread_args_t*)arg;
    master_t* master = args->master;
    int fd = args->client_fd;
    free(args);

    /* Recibimos el handshake del cliente. */
    char* msg = recibir_mensaje(fd);
    if (!msg) {
        liberar_conexion(fd);
        return NULL;
    }

    /* Clasificamos el handshake y delegamos */
    switch (handshake_clasificar(msg)) {
        case HS_QC: {
            enviar_mensaje(PROTO_HANDSHAKE_OK, fd);
            free(msg);
            atender_qc_manager(master, fd);
            return NULL;
        }
        case HS_WORKER: {
            char* worker_id = worker_extraer_id(msg); /* siempre devuelve string heap */
            free(msg); /* ya no necesitamos el mensaje crudo */
            enviar_mensaje(PROTO_HANDSHAKE_OK, fd);
            atender_worker_manager(master, fd, worker_id);
            free(worker_id);
            return NULL;
        }
        case HS_DESCONOCIDO:
        default:
            /* Handshake desconocido: cerramos. */
            free(msg);
            liberar_conexion(fd);
            return NULL;
    }
}

/*
 * Determina el tipo de handshake recibido.
 * - Exacto "HANDSHAKE_QC" -> HS_QC
 * - Prefijo "HANDSHAKE_WORKER" (con o sin ":<id>") -> HS_WORKER
 * - Otro -> HS_DESCONOCIDO
 */
static handshake_kind_t handshake_clasificar(const char* msg) {
    if (strcmp(msg, PROTO_HANDSHAKE_QC) == 0) return HS_QC;
    size_t prelen = strlen(PROTO_HANDSHAKE_WORKER);
    if (strncmp(msg, PROTO_HANDSHAKE_WORKER, prelen) == 0) return HS_WORKER;
    return HS_DESCONOCIDO;
}

/*
 * Extrae el ID del worker de un handshake "HANDSHAKE_WORKER[:<id>]".
 * - Si hay ":<id>", devuelve una copia heap de <id>.
 * - Si no hay ID, devuelve una copia heap de "0".
 * El llamador es responsable de `free()`.
 */
static char* worker_extraer_id(const char* msg) {
    size_t prelen = strlen(PROTO_HANDSHAKE_WORKER);
    if (msg[prelen] == ':' && msg[prelen + 1] != '\0') {
        const char* payload = msg + prelen + 1;
        return strdup(payload);
    }
    return strdup("0");
}
