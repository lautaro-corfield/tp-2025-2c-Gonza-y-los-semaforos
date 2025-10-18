
#include "qc_struct.h"

qc_t * qc_create(int* fd_client, char* nombre_archivo, int32_t prioridad){
    qc_t * new_qc = malloc (sizeof(qc_t));
    new_qc->nombre_archivo = string_duplicate(nombre_archivo);
    new_qc->prioridad = prioridad;
    new_qc->fd = fd_client;
    new_qc->estado = NEW;
    new_qc->worker_asignado = NULL;
    new_qc->id = -1; //Se le asignara el id al entrar a READY
    new_qc->pc = 0;

    pthread_mutex_init(&new_qc->estado_mutex, NULL);
    
    new_qc->aging_wait_ms = 0;
    
    pthread_mutex_init(&new_qc->aging_mutex, NULL);
    new_qc->age_flag = false;

    return new_qc;
}

void qc_destroy(qc_t * qc){
    if (qc == NULL) return;
    if (qc->fd != NULL) {
        close(*(qc->fd));
        free(qc->fd);
    }

    if (qc->nombre_archivo != NULL) free(qc->nombre_archivo);

    pthread_mutex_destroy(&qc->estado_mutex);
    pthread_cond_destroy(&qc->estado_cond);

    free(qc);
}

void qc_age(qc_t* qc){
    
    pthread_mutex_lock(&qc->estado_mutex);
    if (qc->prioridad >= 1)
    {
        qc->prioridad--;
    } else {
        qc->prioridad = 0;
    }
    pthread_mutex_unlock(&qc->estado_mutex);

}

void qc_set_worker(qc_t* qc, worker_t* worker){
    pthread_mutex_lock(&qc->estado_mutex);
    qc->worker_asignado = worker;
    pthread_mutex_unlock(&qc->estado_mutex);
}

worker_t* qc_get_worker(qc_t* qc){
    pthread_mutex_lock(&qc->estado_mutex);
    worker_t* worker = qc->worker_asignado;
    pthread_mutex_unlock(&qc->estado_mutex);

    return worker;
}

void qc_set_estado(qc_t* qc, estado_t estado){
    pthread_mutex_lock(&qc->estado_mutex);
    qc->estado = estado;
    
    if (estado != READY)
    {
        pthread_cond_broadcast(&qc->estado_cond);
    }
    
    pthread_mutex_unlock(&qc->estado_mutex);
}

estado_t qc_get_estado(qc_t* qc){
    pthread_mutex_lock(&qc->estado_mutex);
    estado_t estado = qc->estado;
    pthread_mutex_unlock(&qc->estado_mutex);

    return estado;
}

int qc_get_prioridad(qc_t* qc){
    pthread_mutex_lock(&qc->estado_mutex);
    int prioridad = qc->prioridad;
    pthread_mutex_unlock(&qc->estado_mutex);

    return prioridad;
}

void qc_set_prioridad(int prioridad){
    pthread_mutex_lock(&qc->estado_mutex);
    qc->prioridad = prioridad;
    pthread_mutex_unlock(&qc->estado_mutex);
}

void qc_set_pc(int pc){
    pthread_mutex_lock(&qc->estado_mutex);
    qc->pc = pc;
    pthread_mutex_unlock(&qc->estado_mutex);
}

int qc_get_pc(int pc){
    pthread_mutex_lock(&qc->estado_mutex);
    int pc = qc->pc;
    pthread_mutex_unlock(&qc->estado_mutex);

    return pc;
}


