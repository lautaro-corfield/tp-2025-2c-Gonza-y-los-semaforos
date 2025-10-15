#include "master.h"

extern t_logger* logger; // Logger global, definido en main.c

// --- Forward Declarations de helpers internos ---
static void remove_qc_from_list(t_list* list, qc_t* qc);
static void remove_worker_from_list(t_list* list, worker_t* worker);
static qc_t* remove_qc_by_id(t_list* list, int id);
static worker_t* remove_worker_by_id(t_list* list, int worker_id);

// --- Gestión de Estructuras del Master ---

master_t* master_create(char * tipo_planificador) {
    master = malloc(sizeof(master_t));

    pthread_mutex_init(&master->mutex_lista_workers, NULL);
    master->workers = list_create();
    master->workers_libres = list_create();

    pthread_mutex_init(&master->mutex_lista_queries, NULL);
    sem_init(&master->queries_pendientes, 0, 0);
    master->queries = list_create();
    master->ready = list_create();
    master->exec = list_create();
    master->exit = list_create();

    pthread_mutex_init(&master->mutex_cola_new, NULL);
    master->new = queue_create();

    pthread_mutex_init(&master->mutex_next_query_id, NULL);
    master->next_query_id = 1;

    if (strcmp(tipo_planificador, "PRIORIDADES") == 0) {
        master->next_query = next_query_prioridades;
    } else if (strcmp(tipo_planificador, "FIFO") == 0) {
        master->next_query = next_query_fifo;
    } else {
        master->next_query = next_query_fifo;
    }

    return master;
}

void wrapper_master_destroy(void* elem) {
    worker_destroy((worker_t*) elem);
}

void wrapper_qc_destroy(void* elem) {
    qc_destroy((qc_t*) elem);
}

void master_destroy() {
    pthread_mutex_destroy(&master->mutex_lista_workers);
    list_destroy_and_destroy_elements(master->workers, wrapper_master_destroy);
    list_destroy(master->workers_libres);

    pthread_mutex_destroy(&master->mutex_lista_queries);
    sem_destroy(&master->queries_pendientes);

    list_destroy_and_destroy_elements(master->queries, wrapper_qc_destroy);
    list_destroy(master->ready);
    list_destroy(master->exec);
    list_destroy(master->exit);

    pthread_mutex_destroy(&master->mutex_cola_new);
    queue_destroy(master->new);

    pthread_mutex_destroy(&master->mutex_next_query_id);

    free(master);
}

qc_t* master_new_query(char * path_query, int  prioridad, int* client_fd){

    qc_t * qc = qc_create(client_fd, path_query, prioridad);

    new(qc);

    sem_post(&master->queries_pendientes);

    return qc;
}


qc_t* next_query_fifo(){
    pthread_mutex_lock(&master->mutex_lista_queries);
    qc_t* next = list_is_empty(master->ready) ? NULL : list_get(master->ready, 0);
    pthread_mutex_unlock(&master->mutex_lista_queries);
    return next;
}

qc_t* next_query_prioridades(){
    pthread_mutex_lock(&master->mutex_lista_queries);
    int ready_count = list_size(master->ready);
    if (ready_count == 0) {
        pthread_mutex_unlock(&master->mutex_lista_queries);
        return NULL;
    }

    qc_t* mejor = list_get(master->ready, 0);
    for (int i = 1; i < ready_count; i++) {
        qc_t* candidata = list_get(master->ready, i);
        if (candidata->prioridad < mejor->prioridad) {
            mejor = candidata;
        }
    }

    pthread_mutex_unlock(&master->mutex_lista_queries);
    return mejor;
}

qc_t* siguiente_qc_a_ejecutar(worker_t* worker){
    
    qc_t* qc = master->next_query();

    exec(qc, worker);

    return qc;
}

// -- METRICAS
int master_nivel_multiprogramacion(){
    pthread_mutex_lock(&master->mutex_lista_queries);
    int count = list_size(master->queries);
    pthread_mutex_unlock(&master->mutex_lista_queries);
    return count;
}

int master_worker_count() {
    pthread_mutex_lock(&master->mutex_lista_workers);
    int count = list_size(master->workers);
    pthread_mutex_unlock(&master->mutex_lista_workers);
    return count;
}

// --- Gestión de Workers ---

void master_register_worker(worker_t* worker) {
    pthread_mutex_lock(&master->mutex_lista_workers);
    list_add(master->workers, worker);
    list_add(master->workers_libres, worker);
    pthread_mutex_unlock(&master->mutex_lista_workers);
}

worker_t* master_unregister_worker(int worker_id) {
    worker_t* worker = NULL;

    pthread_mutex_lock(&master->mutex_lista_workers);
    worker = remove_worker_by_id(master->workers, worker_id);
    pthread_mutex_unlock(&master->mutex_lista_workers);
    if (worker == NULL) {
        return NULL;
    }

    if (worker->qc_asignado != NULL) {
        exit_query(worker->qc_asignado->id);
    }

    pthread_mutex_lock(&master->mutex_lista_workers);
    remove_worker_from_list(master->workers_libres, worker);
    pthread_mutex_unlock(&master->mutex_lista_workers);

    return worker;
}



// -- "Metodos" privados

static void remove_qc_from_list(t_list* list, qc_t* qc) {
    if (!list || !qc) return;
    for (int i = 0; i < list_size(list); i++) {
        if (list_get(list, i) == qc) {
            list_remove(list, i);
            break;
        }
    }
}

static void remove_worker_from_list(t_list* list, worker_t* worker) {
    if (!list || !worker) return;
    for (int i = 0; i < list_size(list); i++) {
        if (list_get(list, i) == worker) {
            list_remove(list, i);
            break;
        }
    }
}

static qc_t* remove_qc_by_id(t_list* list, int id) {
    if (!list) return NULL;
    for (int i = 0; i < list_size(list); i++) {
        qc_t* candidate = list_get(list, i);
        if (candidate != NULL && candidate->id == id) {
            return list_remove(list, i);
        }
    }
    return NULL;
}

static worker_t* remove_worker_by_id(t_list* list, int worker_id) {
    if (!list) return NULL;
    for (int i = 0; i < list_size(list); i++) {
        worker_t* candidate = list_get(list, i);
        if (candidate != NULL && candidate->id == worker_id) {
            return list_remove(list, i);
        }
    }
    return NULL;
}



// -- CAMBIOS DE ESTADOS
void new(qc_t* qc) {
    pthread_mutex_lock(&master->mutex_next_query_id);
    qc->id = master->next_query_id++;
    pthread_mutex_unlock(&master->mutex_next_query_id);

    qc->estado = NEW;
    qc->worker_asignado = NULL;

    pthread_mutex_lock(&master->mutex_cola_new);
    queue_push(master->new, qc);
    pthread_mutex_unlock(&master->mutex_cola_new);

    pthread_mutex_lock(&master->mutex_lista_queries);
    qc->estado = READY;
    list_add(master->queries, qc);
    list_add(master->ready, qc);
    pthread_mutex_unlock(&master->mutex_lista_queries);
}

void ready(qc_t* qc) {
    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    if (qc->estado == EXEC) {
        remove_qc_from_list(master->exec, qc);
        if (qc->worker_asignado != NULL) {
            worker_t* worker = qc->worker_asignado;
            qc->worker_asignado = NULL;
            worker->qc_asignado = NULL;
            remove_worker_from_list(master->workers_libres, worker);    //Si por alguna razon el WORKER figuraba LIBRE se 
            list_add(master->workers_libres, worker);                   // Purga para evitar duplicados
        }
    } else if (qc->estado == READY) {
        remove_qc_from_list(master->ready, qc);
    }

    qc->estado = READY;
    list_add(master->ready, qc);

    pthread_mutex_unlock(&master->mutex_lista_queries);
    pthread_mutex_unlock(&master->mutex_lista_workers);
}

void exec(qc_t* qc, worker_t* worker) {
    if (worker == NULL) return;

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    if (qc->estado == READY) {
        remove_qc_from_list(master->ready, qc);
    } else if (qc->estado == EXEC) {
        remove_qc_from_list(master->exec, qc);
    }

    remove_worker_from_list(master->workers_libres, worker);

    qc->estado = EXEC;
    qc->worker_asignado = worker;
    worker->qc_asignado = qc;
    list_add(master->exec, qc);

    pthread_mutex_unlock(&master->mutex_lista_queries);
    pthread_mutex_unlock(&master->mutex_lista_workers);
}

qc_t* exit_query(int query_id){

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    qc_t* qc = remove_qc_by_id(master->queries, query_id);

    if (qc == NULL) {
        pthread_mutex_unlock(&master->mutex_lista_queries);
        pthread_mutex_unlock(&master->mutex_lista_workers);
        return NULL;
    }

    if (qc->estado == READY) {
        remove_qc_from_list(master->ready, qc);
    } else if (qc->estado == EXEC) {
        remove_qc_from_list(master->exec, qc);
        if (qc->worker_asignado != NULL) {
            worker_t* worker = qc->worker_asignado;
            qc->worker_asignado = NULL;
            worker->qc_asignado = NULL;
            remove_worker_from_list(master->workers_libres, worker);
            list_add(master->workers_libres, worker);
        }
    }
    qc->estado = EXIT;
    list_add(master->exit, qc);

    pthread_mutex_unlock(&master->mutex_lista_queries);
    pthread_mutex_unlock(&master->mutex_lista_workers);

    return qc;
}
