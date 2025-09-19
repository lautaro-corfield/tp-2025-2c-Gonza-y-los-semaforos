#ifndef MASTER_H
#define MASTER_H

#include <commons/collections/list.h>
#include <utils/logger.h>
#include <utils/commons_structs.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    
    pthread_mutex_t mutex_lista_workers;
    t_list* workers;
    
    pthread_mutex_t mutex_lista_qcs;
    t_list* qcs;
    
    pthread_mutex_t mutex_lista_pendientes;
    t_list* pendientes;
    
    pthread_mutex_t mutex_lista_exec;
    t_list* exec;

    pthread_mutex_t mutex_lista_pausadas;
    t_list* pausadas; // Lista para queries desalojadas

    pthread_mutex_t mutex_lista_exit;
    t_list* exit;

    int next_query_id;

    // Metodo para creacion de nuevas queries segun planificador
    void (* new_query) (char * path_query, int prioridad);

} master_t;

extern master_t* master;

void new_query_fifo(char * path_query, int prioridad);
void new_query_prioridades(char * path_query, int prioridad);

// --- Planificación ---
void planificar();

// --- Gestión de Workers ---
void master_register_worker(worker_t* worker);
void master_unregister_worker(int fd);
worker_t* master_find_worker_by_fd(int fd);
worker_t* master_find_worker_by_qid(int qid);
worker_t* master_get_free_worker();
int master_worker_count();

// --- Gestión de QCs/Queries ---
void master_add_pending_qc(qc_t* qc);
qc_t* master_find_qc_by_id(int query_id);
void master_assign_query_to_worker(worker_t* worker, qc_t* qc);
void master_worker_finished_query(worker_t* worker);

master_t* master_create(char * tipo_planificador);
void master_destroy();

int master_register_qc(int fd, const char* path, const char* prioridad);
void master_unregister_qc(int fd);
qc_t* master_find_qc_by_id(int query_id);

void master_register_worker(worker_t* worker);
void master_unregister_worker(int fd);
worker_t* master_find_worker_by_fd(int fd);
worker_t* master_get_free_worker();

void master_add_pending_qc(qc_t* qc);
qc_t* master_get_next_pending_qc();

void master_assign_query_to_worker(worker_t* worker, qc_t* qc);
void master_worker_finished_query(worker_t* worker);

int master_worker_count();
int master_qc_count();

#endif
