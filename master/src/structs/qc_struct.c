
#include "qc_struct.h"

qc_t * qc_create(int* fd_client, char* path_query, int32_t prioridad){
    qc_t * new_qc = malloc (sizeof(qc_t));
    new_qc->path = string_duplicate(path_query);
    new_qc->prioridad = prioridad;
    new_qc->fd = fd_client;
    new_qc->worker_asignado = NULL;
    new_qc->estado = NEW;
    new_qc->id = -1; //Se le asignara el id al entrar a READY
    new_qc->pc = 0;
    
    pthread_mutex_init(&new_qc->prioridad_mutex, NULL);
    pthread_mutex_init(&new_qc->conectado_mutex, NULL);
    new_qc->conectado = true;

    return new_qc;
}

void qc_destroy(qc_t * qc){
    if (qc == NULL) return;
    if (qc->fd != NULL) {
        close(*(qc->fd));
        free(qc->fd);
    }

    if (qc->path != NULL) free(qc->path);
    free(qc);
}