#ifndef UTILS_COMMONS_STRUCTS_H_
#define UTILS_COMMONS_STRUCTS_H_

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "utils/logger.h"
#include <commons/config.h>

// Estructuras compartidas entre módulos

// Estado de una query

//Se usa ??
typedef enum {
    QUERY_PENDING,
    QUERY_EXECUTING,
    QUERY_PAUSED,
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
    char* operandos;
    t_list* lista_operandos;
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
    int32_t worker_id;
    int tam_pagina;
    int ejecutando_qc_id;
    pthread_mutex_t mutex_interrupcion;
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
