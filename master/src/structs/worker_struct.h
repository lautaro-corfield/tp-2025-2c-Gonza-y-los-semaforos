#ifndef WORKER_STRUCT_H_
#define WORKER_STRUCT_H_

#include <stdint.h>
#include <stdbool.h>
#include <semaphore.h>
#include <pthread.h>

#include <commons/string.h>

#include "utils/logger.h"

struct qc; 
typedef struct qc qc_t;

typedef struct worker {
    int* fd_principal;
    int* fd_interruptor;
    sem_t* inicializado;
    qc_t* qc_asignado; // Query Control asignado -> NULL si no tiene asignado QC
    int32_t id; // ID del Worker 
    pthread_mutex_t state;
} worker_t;

/**
 * Crea un worker con su fd principal y lo inicializa.
 * INFO: El fd_interruptor y el qc_asignado se asignaran luego.
 * Usando worker_add_interruptor y al worker_add_query.
 */
worker_t * worker_create(int32_t id,int* fd_principal);

/**
 * 
 * WARNING: Cierra los fds del Worker
 * Devuelve el QC que tenia asignado para que se pueda o reasignar si es necesario.
 */
qc_t* worker_destroy(worker_t * worker);

qc_t* worker_get_query(worker_t * worker);

qc_t* worker_return_query(worker_t* worker);

void worker_set_query(worker_t* worker, qc_t* qc);

#endif // QC_STRUCT_H_
