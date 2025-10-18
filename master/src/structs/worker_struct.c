
#include "worker_struct.h"

worker_t * worker_create(int32_t id, int* fd_principal){
    worker_t * new_worker = malloc (sizeof(worker_t));
    new_worker->fd_principal = fd_principal;
    new_worker->fd_interruptor = NULL;
    new_worker->qc_asignado = NULL;
    new_worker->id = id;
    new_worker->interrupt_pending = false;
    pthread_mutex_init(&new_worker->interrupt_mutex, NULL);
    pthread_mutex_init(&new_worker->state, NULL);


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

    pthread_mutex_destroy(&worker->interrupt_mutex);
    pthread_mutex_destroy(&worker->state);

    sem_close(worker->inicializado);

    qc_t* qc = worker->qc_asignado;
    free(worker);
    
    return qc;
}


qc_t* worker_get_query(worker_t* worker){
    pthread_mutex_lock(&worker->state);
    qc_t* qc = worker->qc_asignado;
    pthread_mutex_unlock(&worker->state);
    return qc;
}


qc_t* worker_return_query(worker_t* worker){
    pthread_mutex_lock(&worker->state);
    qc_t* qc = worker->qc_asignado;
    worker->qc_asignado = NULL;
    pthread_mutex_unlock(&worker->state);
    return qc;
}

void worker_set_query(worker_t* worker, qc_t* qc){
    pthread_mutex_lock(&worker->state);
    worker->qc_asignado = qc;
    pthread_mutex_unlock(&worker->state);
}