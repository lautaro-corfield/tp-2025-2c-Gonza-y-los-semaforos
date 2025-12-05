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

#include "asistants/qc_aging.h"
typedef enum {
    PLANIFICADOR_FIFO,
    PLANIFICADOR_PRIORIDADES
} planificador_t;

typedef struct {
    qc_t* query_solicitante;
    qc_t* query_victima;
} interrupt_t;

typedef struct {

    planificador_t planificador;
    int aging_time;

    // LOS RECURSOS SE PIDEN EN EL SIGUIENTE ORDEN
    // WORKERS - QUERIES - PENDING - INTERRUPTIONS
    pthread_mutex_t mutex_lista_pending;
    t_list* workers_pending;

    pthread_mutex_t mutex_lista_workers;
    t_list* workers;
    t_list* workers_libres;

    pthread_mutex_t mutex_lista_queries;
    t_list* queries;
    t_list* ready;
    t_list* exec;
    t_list* exit;

    pthread_mutex_t mutex_interruptions;
    t_list* interruptions;

    pthread_mutex_t mutex_next_query_id;
    int next_query_id;

    // Metodo para creacion de nuevas queries segun planificador
    qc_t* (* next_query) (void);

} master_t;

extern master_t* master;


// --- Gestión de Estructuras del Master ---

master_t* master_create(char * tipo_planificador, int aging_time);

void wrapper_master_destroy(void* elem);
void wrapper_qc_destroy(void* elem);

void master_destroy();

void master_new_query(qc_t* qc);

qc_t* next_query_fifo();
qc_t* next_query_prioridades();

// -- METRICAS
int master_nivel_multiprogramacion();
int master_worker_count();

int master_aging_time();

// --- Gestión de Workers ---

void master_worker_connected(worker_t* worker);
void master_register_worker(worker_t* worker);
worker_t* master_get_pending_worker(int worker_id);
void master_worker_disconnected(worker_t* worker);

// -- "Metodos" publicos

bool master_age_query(qc_t* qc);
void master_new_query(qc_t* qc);

qc_t* master_obtener_victima(qc_t* nueva);
void request_interrupt(worker_t* worker, const char* motivo);

void master_worker_end(worker_t* worker, char* motivo);
void master_worker_interrupted(worker_t* worker,int qc, char* motivo);



void master_qc_disconnected(qc_t* qc);



// -- "Metodos" Interrupted
interrupt_t* create_interrupt(qc_t* qc_victima, qc_t* qc_solicitante);
void master_create_interrupt(qc_t* qc_victima, qc_t* qc_solicitante);
interrupt_t* master_get_interrupt(worker_t* worker);


#endif
