#include "master.h"

extern t_logger* logger; // Logger global, definido en main.c

// --- Forward Declarations de helpers internos ---
static void remove_qc_from_list(t_list* list, qc_t* qc);
static void remove_worker_from_list(t_list* list, worker_t* worker);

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

void master_unregister_worker(worker_t* worker){

    if (worker == NULL)
    {
        return;
    }
    
    if (worker->qc_asignado != NULL) {
        exit_query(worker->qc_asignado);
    }

    pthread_mutex_lock(&master->mutex_lista_workers);
    
    remove_worker_from_list(master->workers, worker);
    remove_worker_from_list(master->workers_libres, worker);

    pthread_mutex_unlock(&master->mutex_lista_workers);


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

// -- CAMBIOS DE ESTADOS
void new(qc_t* qc) {
    pthread_mutex_lock(&master->mutex_next_query_id);
    qc->id = master->next_query_id++;
    pthread_mutex_unlock(&master->mutex_next_query_id);

    pthread_mutex_lock(&master->mutex_lista_queries);
    qc->estado = READY;
    list_add(master->queries, qc);
    list_add(master->ready, qc);
    pthread_mutex_unlock(&master->mutex_lista_queries);


    sem_post(&master->queries_pendientes); // Como una Query entro a READY, damos señal de que hay queries pendientes
}

void ready(qc_t* qc) {
    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    if (qc->estado == EXEC) {
        remove_qc_from_list(master->exec, qc);
        if (qc->worker_asignado != NULL) {              // Si paso EXEC -> READY se libera el WORKER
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


    sem_post(&master->queries_pendientes); // Como una Query entro a READY, damos señal de que hay queries pendientes
}

qc_t* exec(worker_t* worker) {

    sem_wait(&master->queries_pendientes); //Se bloquea Hasta que haya un QC para atender

    if (worker == NULL) return NULL;

    qc_t* qc = master->next_query();
    if (qc == NULL) return NULL;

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

    return qc;
}

void exit(qc_t* qc){

    if (qc == NULL) return;

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    remove_qc_from_list(master->queries, qc);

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
    list_add(master->exit, qc); // Se acumulan en lista exit, sino se puede no guardar, retornar y el usuario debe liberar.

    pthread_mutex_unlock(&master->mutex_lista_queries);
    pthread_mutex_unlock(&master->mutex_lista_workers);

}
