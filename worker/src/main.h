#ifndef WORKER_H
#define WORKER_H

#include <utils/logger.h>
#include <commons/config.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/commons_structs.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h> // Para el timestamp
#include <stdio.h> // Para FILE*

// --- Structs y Prototipos ---

// Contexto de la query que se está ejecutando
typedef struct {
    qc_t* query;
    int lines_processed; // Ejemplo de estado: líneas procesadas de un archivo
} worker_execution_context_t;


static bool inicializar(worker_resources_t* res, int argc, char* argv[]);
static bool conectar_a_servidores(worker_resources_t* res);
static void realizar_handshake_worker(int socket, const char* worker_id, t_logger* logger);
static void liberar_recursos(worker_resources_t* res);

// --- Lógica del Worker ---
static void process_master_request(worker_resources_t* res, worker_execution_context_t* ctx);
static void do_work_unit(worker_resources_t* res, worker_execution_context_t* ctx);
static void handle_preemption(worker_resources_t* res, worker_execution_context_t* ctx);
static void start_new_query(worker_resources_t* res, worker_execution_context_t* ctx, t_package* pkg);

#endif