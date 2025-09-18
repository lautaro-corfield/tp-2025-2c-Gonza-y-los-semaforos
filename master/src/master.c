#include "master.h"

void new_query_fifo(char * path_query, int prioridad){
    
    // TODO : Implementar

    //Paso 1. Agrego worker a la lista.
}

void new_query_prioridades(char * path_query, int prioridad){
    // TODO : Implementar
}

// CREACION Y DESTRUCCION DEL MASTER
master_t* master_create(char * tipo_planificador) {
    master_t* master = malloc(sizeof(master_t));
    if (!master) return NULL;
    
    master->workers = list_create();
    master->qcs = list_create();
    master->pendientes = list_create();
    master->next_query_id = 0;
    
    if (!master->workers || !master->qcs || !master->pendientes) {
        list_destroy(master->workers);
        list_destroy(master->qcs);
        list_destroy(master->pendientes);
        free(master);
        return NULL;
    }
    
    //TODO: borrar luego
    tipo_planificador = "FIFO"; // Por defecto FIFO
    if (strcmp(tipo_planificador, "FIFO") == 0) {
        master->new_query = new_query_fifo;
    } else {
        list_destroy(master->workers);
        list_destroy(master->qcs);
        list_destroy(master->pendientes);
        free(master);
        return NULL;
    }


    pthread_mutex_init(&master->mutex_lista_pendientes, NULL);
    pthread_mutex_init(&master->mutex_lista_qcs, NULL);
    pthread_mutex_init(&master->mutex_lista_workers, NULL);

    return master;
}

void master_destroy() {
    if (!master) return;
    
    list_destroy_and_destroy_elements(master->workers, free);
    list_destroy_and_destroy_elements(master->qcs, free);
    list_destroy_and_destroy_elements(master->pendientes, free);
    pthread_mutex_destroy(&master->mutex_lista_pendientes);
    pthread_mutex_destroy(&master->mutex_lista_qcs);
    pthread_mutex_destroy(&master->mutex_lista_workers);
    
    free(master);
}

//Workers
void agregar_worker(int fd, char id[64], bool busy, int current_qid){
    list_add(
        master->workers, 
        worker_create(fd, id, busy, current_qid)
    );   
}

void eliminar_worker_condicion(bool(*condition)(void*)){
    worker_t *worked_eliminado = list_remove_by_condition(master->workers, condition);
    free(worked_eliminado);
}

worker_t* worker_create(int fd, char id[64], bool busy, int current_qid) {
    worker_t* worker = malloc(sizeof(worker_t));
    worker->fd = fd;
    worker->id = id;
    worker->busy = busy;
    worker->current_qid = current_qid;
    return worker;
}


// TODO :: Reveer estas funciones
/*
int master_register_qc(master_t* master, int fd, const char* path, const char* prioridad) {
    if (!master || !path || !prioridad) return -1;
    
    qc_t* qc = malloc(sizeof(qc_t));
    if (!qc) return -1;
    
    pthread_mutex_lock(&master->mutex);
    qc->fd = fd;
    qc->query_id = master->next_query_id++;
    snprintf(qc->path, sizeof(qc->path), "%s", path);
    snprintf(qc->prioridad, sizeof(qc->prioridad), "%s", prioridad);
    list_add(master->qcs, qc);
    int query_id = qc->query_id;
    int nworkers = list_size(master->workers);
    pthread_mutex_unlock(&master->mutex);
    
    logger_info(master->logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %s - Id asignado: %d. Nivel multiprogramación %d", 
             path, prioridad, query_id, nworkers);
    
    return query_id;
}

void master_unregister_qc(master_t* master, int fd) {
    if (!master) return;
    
    pthread_mutex_lock(&master->mutex);
    for (int i = 0; i < list_size(master->qcs); ++i) {
        qc_t* qc = list_get(master->qcs, i);
        if (qc->fd == fd) {
            qc_t* removed = list_remove(master->qcs, i);
            logger_info(master->logger, "## Se desconecta un Query Control. Se finaliza la Query %d con prioridad %s. Nivel multiprogramación %d", 
                     removed->query_id, removed->prioridad, list_size(master->workers));
            free(removed);
            break;
        }
    }
    pthread_mutex_unlock(&master->mutex);
}

qc_t* master_find_qc_by_id(master_t* master, int query_id) {
    if (!master) return NULL;
    
    pthread_mutex_lock(&master->mutex);
    for (int i = 0; i < list_size(master->qcs); ++i) {
        qc_t* qc = list_get(master->qcs, i);
        if (qc->query_id == query_id) {
            pthread_mutex_unlock(&master->mutex);
            return qc;
        }
    }
    pthread_mutex_unlock(&master->mutex);
    return NULL;
}

void master_register_worker(master_t* master, worker_t* worker) {
    if (!master || !worker) return;
    
    pthread_mutex_lock(&master->mutex);
    list_add(master->workers, worker);
    int cant = list_size(master->workers);
    pthread_mutex_unlock(&master->mutex);
    
    logger_info(master->logger, "## Se conecta el Worker %s - Cantidad total de Workers: %d", worker->id, cant);
}

void master_unregister_worker(master_t* master, int fd) {
    if (!master) return;
    
    char worker_id_copy[64];
    int last_qid = -1;
    
    pthread_mutex_lock(&master->mutex);
    for (int i = 0; i < list_size(master->workers); ++i) {
        worker_t* worker = list_get(master->workers, i);
        if (worker->fd == fd) {
            snprintf(worker_id_copy, sizeof(worker_id_copy), "%s", worker->id);
            last_qid = worker->current_qid;
            worker_t* removed = list_remove(master->workers, i);
            free(removed);
            break;
        }
    }
    int cant = list_size(master->workers);
    pthread_mutex_unlock(&master->mutex);
    
    if (last_qid >= 0) {
        logger_info(master->logger, "## Se desconecta el Worker %s - Se finaliza la Query %d - Cantidad total de Workers: %d", 
                 worker_id_copy, last_qid, cant);
    } else {
        logger_info(master->logger, "## Se desconecta el Worker %s - Cantidad total de Workers: %d", worker_id_copy, cant);
    }
}

worker_t* master_find_worker_by_fd(master_t* master, int fd) {
    if (!master) return NULL;
    
    pthread_mutex_lock(&master->mutex);
    for (int i = 0; i < list_size(master->workers); ++i) {
        worker_t* worker = list_get(master->workers, i);
        if (worker->fd == fd) {
            pthread_mutex_unlock(&master->mutex);
            return worker;
        }
    }
    pthread_mutex_unlock(&master->mutex);
    return NULL;
}

worker_t* master_get_free_worker(master_t* master) {
    if (!master) return NULL;
    
    pthread_mutex_lock(&master->mutex);
    for (int i = 0; i < list_size(master->workers); ++i) {
        worker_t* worker = list_get(master->workers, i);
        if (!worker->busy) {
            worker->busy = true;
            pthread_mutex_unlock(&master->mutex);
            return worker;
        }
    }
    pthread_mutex_unlock(&master->mutex);
    return NULL;
}

void master_add_pending_qc(master_t* master, qc_t* qc) {
    if (!master || !qc) return;
    
    pthread_mutex_lock(&master->mutex);
    list_add(master->pendientes, qc);
    pthread_mutex_unlock(&master->mutex);
}

qc_t* master_get_next_pending_qc(master_t* master) {
    if (!master) return NULL;
    
    pthread_mutex_lock(&master->mutex);
    qc_t* qc = list_size(master->pendientes) > 0 ? list_remove(master->pendientes, 0) : NULL;
    pthread_mutex_unlock(&master->mutex);
    return qc;
}

void master_assign_query_to_worker(master_t* master, worker_t* worker, qc_t* qc) {
    if (!master || !worker || !qc) return;
    
    worker->busy = true;
    worker->current_qid = qc->query_id;
    
    logger_info(master->logger, "## Se envía la Query %d al Worker %s", qc->query_id, worker->id);
}

void master_worker_finished_query(master_t* master, worker_t* worker) {
    if (!master || !worker) return;
    
    worker->busy = false;
    worker->current_qid = -1;
}

int master_worker_count(master_t* master) {
    if (!master) return 0;
    
    pthread_mutex_lock(&master->mutex);
    int count = list_size(master->workers);
    pthread_mutex_unlock(&master->mutex);
    return count;
}

int master_qc_count(master_t* master) {
    if (!master) return 0;
    
    pthread_mutex_lock(&master->mutex);
    int count = list_size(master->qcs);
    pthread_mutex_unlock(&master->mutex);
    return count;
}
*/