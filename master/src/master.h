#ifndef MASTER_H
#define MASTER_H

#include <commons/collections/list.h>
#include <utils/logger.h>
#include <utils/commons_structs.h>
#include <pthread.h>

typedef struct {
    
    pthread_mutex_t mutex_lista_workers;
    t_list* workers;
    
    pthread_mutex_t mutex_lista_qcs;
    t_list* qcs;
    
    pthread_mutex_t mutex_lista_pendientes;
    t_list* pendientes;
    
    int next_query_id;

    // Metodo para creacion de nuevas queries segun planificador
    void (* new_query) (char * path_query, int prioridad);

} master_t;


void new_query_fifo(char * path_query, int prioridad);
void new_query_prioridades(char * path_query, int prioridad);

master_t* master_create();
void master_destroy(master_t* master);

int master_register_qc(master_t* master, int fd, const char* path, const char* prioridad);
void master_unregister_qc(master_t* master, int fd);
qc_t* master_find_qc_by_id(master_t* master, int query_id);

void master_register_worker(master_t* master, worker_t* worker);
void master_unregister_worker(master_t* master, int fd);
worker_t* master_find_worker_by_fd(master_t* master, int fd);
worker_t* master_get_free_worker(master_t* master);

void master_add_pending_qc(master_t* master, qc_t* qc);
qc_t* master_get_next_pending_qc(master_t* master);

void master_assign_query_to_worker(master_t* master, worker_t* worker, qc_t* qc);
void master_worker_finished_query(master_t* master, worker_t* worker);

int master_worker_count(master_t* master);
int master_qc_count(master_t* master);

#endif