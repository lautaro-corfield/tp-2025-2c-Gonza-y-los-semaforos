#ifndef MASTER_H
#define MASTER_H

#include <utils/logger.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#include <commons/collections/list.h>
#include <commons/collections/queue.h>

#include <utils/protocol.h>
#include <utils/commons_structs.h>
#include <utils/comunication/comunication.h>

#include "structs/worker_struct.h"
#include "structs/qc_struct.h"

typedef struct {
    
    pthread_mutex_t mutex_lista_workers;
    t_list* workers;
    t_list* workers_libres;

    pthread_mutex_t mutex_lista_queries;
    sem_t queries_pendientes;
    t_list* queries;
    t_list* ready;
    t_list* exec;

    pthread_mutex_t mutex_next_query_id;
    int next_query_id;

    // Metodo para creacion de nuevas queries segun planificador
    qc_t* (* next_query) (void);

} master_t;

extern master_t* master;

// --- Gestión de Estructuras del Master ---

master_t* master_create(char * tipo_planificador);

void wrapper_master_destroy(void* elem);
void wrapper_qc_destroy(void* elem);

void master_destroy();

qc_t* next_query_fifo();
qc_t* next_query_prioridades();

// -- METRICAS
int master_nivel_multiprogramacion();
int master_worker_count();

// --- Gestión de Workers ---

void master_register_worker(worker_t* worker);
void master_unregister_worker(worker_t* worker);

// -- CAMBIOS DE ESTADOS
void new(qc_t* qc);

void ready(qc_t* qc);

qc_t* exec(worker_t* worker);

void exit(qc_t* qc);



#endif
