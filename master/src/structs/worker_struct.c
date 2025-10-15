
#include "worker_struct.h"

worker_t * worker_create(int32_t id, int* fd_principal){
    worker_t * new_worker = malloc (sizeof(worker_t));
    new_worker->fd_principal = fd_principal;
    new_worker->fd_interruptor = NULL;
    new_worker->qc_asignado = NULL;
    new_worker->id = id;

    sem_init(new_worker->inicializado, 0, 0);

    return new_worker;
}

qc_t* worker_destroy(worker_t * worker){
    if (worker == NULL) return NULL;
    if (worker->fd_principal != NULL) {
        close(*(worker->fd_principal));
        free(worker->fd_principal);
    }
    if (worker->fd_interruptor != NULL) {
        close(*(worker->fd_interruptor));
        free(worker->fd_interruptor);
    }
    
    qc_t* qc = worker->qc_asignado;
    free(worker);
    
    return qc;
}