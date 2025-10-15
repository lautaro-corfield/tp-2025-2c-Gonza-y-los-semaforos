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

master_t* master_create(char * tipo_planificador);
void master_destroy();

// -- Mensajes

qc_t* master_new_query(char * path_query, int  prioridad, int* client_fd);
qc_t* exit_query(int query_id);

// -- METRICAS

int master_worker_count();
int master_nivel_multiprogramacion();

// --- Algoritmos de Planificacion
qc_t* next_query_fifo(void);
qc_t* next_query_prioridades(void);

qc_t* siguiente_qc_a_ejecutar(worker_t* worker);

// --- Gestión de Workers ---
void master_register_worker(worker_t* worker);
worker_t* master_unregister_worker(int worker_id);

int master_worker_count();
int master_nivel_multiprogramacion();



#endif
