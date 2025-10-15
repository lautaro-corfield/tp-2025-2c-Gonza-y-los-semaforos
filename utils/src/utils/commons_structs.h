#ifndef UTILS_COMMONS_STRUCTS_H_
#define UTILS_COMMONS_STRUCTS_H_

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "utils/logger.h"
#include <commons/config.h>

// Estructuras compartidas entre módulos

// Estado de una query
typedef enum {
    QUERY_PENDING,
    QUERY_EXECUTING,
    QUERY_PAUSED,
    QUERY_FINISHED
} query_status_t;

// Estados robustos del worker
typedef enum {
    WORKER_STATE_FREE,
    WORKER_STATE_EXECUTING,
    WORKER_STATE_PREEMPTING,
    WORKER_STATE_TIMEOUT,
    WORKER_STATE_DISCONNECTED
} worker_state_t;

// Contexto de preemption para timeouts
typedef struct {
    time_t preempt_sent_time;
    bool waiting_ack;
    int timeout_seconds;
} preemption_context_t;

// Contexto de ejecución de query para context switch
typedef struct {
    int program_counter;
    int lines_processed;
    char* current_instruction;
    // Estado adicional si es necesario
} query_execution_context_t;

// Identifica un Worker conectado al Master (versión robusta)
// typedef struct {
//     int fd;
//     char id[64];
//     worker_state_t state;               // Estado robusto en lugar de bool busy
//     int current_qid;                    // es el id del query control asignado ??
//     preemption_context_t preempt_ctx;   // Contexto de preemption
//     time_t last_activity;               // Para detectar workers inactivos
//     pthread_mutex_t inicializado;       //mutex para manejar inicializacion - Se inicializa cuando el interrupt se conecta a master.
// } worker_t;

// Representa un Query Control conectado y su solicitud
/*typedef struct {
    int32_t fd;
    uint32_t query_id;
    char* path;
    uint32_t prioridad;
    query_status_t status; // Estado actual de la query
    query_execution_context_t* execution_context; // Contexto para reanudar
    time_t created_time;   // Para aging
    time_t last_scheduled; // Para estadísticas
} qc_t;*/

// typedef struct {
//     char* path;
//     int pc;
//     int prioridad;
//     t_list* instrucciones;
//     query_status_t status; // Estado actual de la query
// } qc_t;

/*
EJEMPLO: 

Operador: CREATE
    Operando 1: MATERIAS:BASE

Operador: TRUNCATE
    Operando 1: MATERIAS:BASE
    Operando 2: 1024

Operador: WRITE
    Operando 1: MATERIAS:BASE
    Operando 2: 0
    Operando 3: SISTEMAS_OPERATIVOS
*/
typedef struct {
    char* operador;
    char** operandos;
    int cantidad_operandos;
} t_instruccion;

// Recursos comunes del proceso Worker
typedef struct {
    t_logger* logger;
    t_config* config;
} app_resources_base_t;

// Recursos comunes del proceso Worker
typedef struct {
    app_resources_base_t base;
    int master_fd;
    int interrupter_fd;
    int storage_fd;
    const char* worker_id;
} worker_resources_t;

// Recursos comunes del proceso Query Control
typedef struct {
    app_resources_base_t base;
    int socket_master;
} qc_resources_t;

// Constantes para timeouts y límites
#define PREEMPT_TIMEOUT_SECONDS 5
#define WORKER_ACTIVITY_TIMEOUT_SECONDS 30
#define MAX_PREEMPTION_RETRIES 3

// Funciones auxiliares para estados
const char* worker_state_to_string(worker_state_t state);
const char* query_status_to_string(query_status_t status);

// Funciones auxiliares para contexto de ejecución
query_execution_context_t* create_execution_context(int pc, int lines_processed, const char* instruction);
void destroy_execution_context(query_execution_context_t* ctx);

// Funciones auxiliares para contexto de preemption
void init_preemption_context(preemption_context_t* ctx);
bool is_preemption_timeout(const preemption_context_t* ctx);
void start_preemption_timeout(preemption_context_t* ctx);
void clear_preemption_timeout(preemption_context_t* ctx);

#endif // UTILS_COMMONS_STRUCTS_H_
