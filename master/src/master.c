#include "master.h"
#include <utils/protocol.h>
#include <utils/comunication/comunication.h>

extern t_logger* logger; // Logger global, definido en main.c

// --- Prototipos Internos ---
qc_t* find_highest_priority_pending();
qc_t* find_highest_priority_ready(); // Considera tanto pendientes como pausadas
worker_t* find_worker_for_preemption(int priority_level);
void send_query_to_worker(worker_t* worker, qc_t* qc);

// --- Planificador ---

void planificar() {
    pthread_mutex_lock(&master->mutex_lista_pendientes);
    pthread_mutex_lock(&master->mutex_lista_pausadas);
    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_exec);

    // 1. Buscar la query de mayor prioridad (pendientes y pausadas)
    worker_t* free_worker = master_get_free_worker();
    qc_t* ready_qc = find_highest_priority_ready();

    if (free_worker && ready_qc) {
        loggear_info(logger, "Planificador: Worker libre (%s) y query %s (%d) encontrados.",
                    free_worker->id,
                    (ready_qc->status == QUERY_PENDING ? "pendiente" : "pausada"),
                    ready_qc->query_id);

        // Mover de pendientes/pausadas a exec
        if (ready_qc->status == QUERY_PENDING) {
            list_remove_element(master->pendientes, ready_qc);
        } else if (ready_qc->status == QUERY_PAUSED) {
            list_remove_element(master->pausadas, ready_qc);
            loggear_info(logger, "Reanudando query pausada %d (PC: %d, LP: %d)",
                        ready_qc->query_id,
                        ready_qc->execution_context->program_counter,
                        ready_qc->execution_context->lines_processed);
        }

        list_add(master->exec, ready_qc);
        ready_qc->status = QUERY_EXECUTING;

        // Asignar y enviar
        master_assign_query_to_worker(free_worker, ready_qc);
        send_query_to_worker(free_worker, ready_qc);

    } else if (!free_worker && ready_qc) {
        // 2. No hay workers libres, pero hay queries. Intentar desalojar.
        loggear_info(logger, "Planificador: No hay workers libres. Buscando candidato para desalojo para la query %d (prioridad %d).", ready_qc->query_id, ready_qc->prioridad);

        worker_t* worker_to_preempt = find_worker_for_preemption(ready_qc->prioridad);

        if (worker_to_preempt) {
            loggear_info(logger, "Planificador: Se desalojará al Worker %s (estado: %s) para ejecutar la query %d.",
                        worker_to_preempt->id, worker_state_to_string(worker_to_preempt->state), ready_qc->query_id);

            // ATOMIC STATE TRANSITION: Cambiar estado ANTES de enviar señal
            worker_to_preempt->state = WORKER_STATE_PREEMPTING;
            start_preemption_timeout(&worker_to_preempt->preempt_ctx);

            // Enviar orden de desalojo
            t_package* preempt_pkg = create_package(WORKER_PREEMPT, NULL);
            send_package(worker_to_preempt->fd, preempt_pkg);
            destroy_package(preempt_pkg);

            loggear_info(logger, "Orden WORKER_PREEMPT enviada a Worker %s. Estado: %s. Esperando ACK...",
                        worker_to_preempt->id, worker_state_to_string(worker_to_preempt->state));

            // NO MOVER LA QUERY A PAUSADAS AQUÍ
            // Esto se hará cuando llegue PREEMPT_ACK en worker_manager.c
        }
    }

    pthread_mutex_unlock(&master->mutex_lista_exec);
    pthread_mutex_unlock(&master->mutex_lista_workers);
    pthread_mutex_unlock(&master->mutex_lista_pausadas);
    pthread_mutex_unlock(&master->mutex_lista_pendientes);
}

// --- Implementación de Lógica de Queries ---

void new_query_fifo(char * path_query, int prioridad){
    // Implementación FIFO simple
    qc_t* qc = malloc(sizeof(qc_t));
    qc->path = strdup(path_query);
    qc->prioridad = prioridad;
    qc->status = QUERY_PENDING;
    qc->query_id = master->next_query_id++;
    qc->execution_context = create_execution_context(0, 0, "INIT");
    qc->created_time = time(NULL);
    qc->last_scheduled = 0;

    master_add_pending_qc(qc);
    loggear_info(logger, "Nueva query %d (FIFO) añadida a pendientes.", qc->query_id);
    planificar();
}

void new_query_prioridades(char * path_query, int prioridad){
    qc_t* qc = malloc(sizeof(qc_t));
    qc->path = strdup(path_query);
    qc->prioridad = prioridad;
    qc->status = QUERY_PENDING;
    qc->query_id = master->next_query_id++;
    qc->execution_context = create_execution_context(0, 0, "INIT");
    qc->created_time = time(NULL);
    qc->last_scheduled = 0;

    master_add_pending_qc(qc);
    loggear_info(logger, "Nueva query %d (Prioridad: %d) añadida a pendientes.", qc->query_id, qc->prioridad);
    planificar();
}

// --- Funciones Auxiliares del Planificador ---

qc_t* find_highest_priority_pending() {
    // Devuelve la query con mayor prioridad (menor valor numérico)
    if (list_is_empty(master->pendientes)) return NULL;
    
    t_list_iterator* it = list_iterator_create(master->pendientes);
    qc_t* best_qc = list_iterator_next(it);

    while(list_iterator_has_next(it)) {
        qc_t* current_qc = list_iterator_next(it);
        if (current_qc->prioridad < best_qc->prioridad) {
            best_qc = current_qc;
        }
    }
    list_iterator_destroy(it);
    return best_qc;
}

qc_t* find_highest_priority_ready() {
    // Busca la query de mayor prioridad entre pendientes y pausadas
    qc_t* best_pending = NULL;
    qc_t* best_paused = NULL;

    // Buscar mejor en pendientes
    if (!list_is_empty(master->pendientes)) {
        t_list_iterator* it = list_iterator_create(master->pendientes);
        best_pending = list_iterator_next(it);

        while(list_iterator_has_next(it)) {
            qc_t* current_qc = list_iterator_next(it);
            if (current_qc->prioridad < best_pending->prioridad) {
                best_pending = current_qc;
            }
        }
        list_iterator_destroy(it);
    }

    // Buscar mejor en pausadas
    if (!list_is_empty(master->pausadas)) {
        t_list_iterator* it = list_iterator_create(master->pausadas);
        best_paused = list_iterator_next(it);

        while(list_iterator_has_next(it)) {
            qc_t* current_qc = list_iterator_next(it);
            if (current_qc->prioridad < best_paused->prioridad) {
                best_paused = current_qc;
            }
        }
        list_iterator_destroy(it);
    }

    // Comparar y devolver la mejor
    if (best_pending && best_paused) {
        return (best_pending->prioridad <= best_paused->prioridad) ? best_pending : best_paused;
    } else if (best_pending) {
        return best_pending;
    } else {
        return best_paused;
    }
}

worker_t* find_worker_for_preemption(int priority_level) {
    // Busca un worker que esté ejecutando una query de prioridad MENOR (mayor valor numérico)
    if (list_is_empty(master->exec)) return NULL;

    worker_t* worker_to_preempt = NULL;
    int max_priority = -1;

    void find_preemptable(void* element) {
        qc_t* current_qc = (qc_t*)element;
        if (current_qc->prioridad > priority_level) { // Si la prioridad actual es más baja que la nueva
            if (worker_to_preempt == NULL || current_qc->prioridad > max_priority) {
                max_priority = current_qc->prioridad;
                worker_to_preempt = master_find_worker_by_qid(current_qc->query_id);
            }
        }
    }

    list_iterate(master->exec, find_preemptable);
    return worker_to_preempt;
}

void send_query_to_worker(worker_t* worker, qc_t* qc) {
    t_buffer* buffer = buffer_create(0);
    buffer_add(buffer, &qc->query_id, sizeof(uint32_t));
    buffer_add_string(buffer, qc->path);
    buffer_add(buffer, &qc->prioridad, sizeof(uint32_t));

    // Enviar contexto de ejecución para context switch
    buffer_add(buffer, &qc->execution_context->program_counter, sizeof(int));
    buffer_add(buffer, &qc->execution_context->lines_processed, sizeof(int));
    buffer_add_string(buffer, qc->execution_context->current_instruction ? qc->execution_context->current_instruction : "INIT");

    t_package* pkg = create_package(QUERY_REQUEST, buffer);
    send_package(worker->fd, pkg);
    destroy_package(pkg);

    qc->last_scheduled = time(NULL);
    loggear_info(logger, "## Se envía la Query %d al Worker %s (PC: %d, LP: %d)",
                qc->query_id, worker->id, qc->execution_context->program_counter, qc->execution_context->lines_processed);
}


// --- Gestión de Estructuras del Master ---

master_t* master_create(char * tipo_planificador) {
    master = malloc(sizeof(master_t));
    master->workers = list_create();
    master->qcs = list_create();
    master->pendientes = list_create();
    master->exec = list_create();
    master->pausadas = list_create();
    master->exit = list_create();
    master->next_query_id = 1;

    if (strcmp(tipo_planificador, "PRIORIDADES") == 0) {
        master->new_query = new_query_prioridades;
    } else {
        master->new_query = new_query_fifo;
    }

    pthread_mutex_init(&master->mutex_lista_workers, NULL);
    pthread_mutex_init(&master->mutex_lista_qcs, NULL);
    pthread_mutex_init(&master->mutex_lista_pendientes, NULL);
    pthread_mutex_init(&master->mutex_lista_exec, NULL);
    pthread_mutex_init(&master->mutex_lista_pausadas, NULL);
    pthread_mutex_init(&master->mutex_lista_exit, NULL);

    return master;
}

void master_destroy() { /* ... */ }

// --- Gestión de Workers ---

void master_register_worker(worker_t* worker) {
    pthread_mutex_lock(&master->mutex_lista_workers);
    list_add(master->workers, worker);
    pthread_mutex_unlock(&master->mutex_lista_workers);
}

void master_unregister_worker(int fd) {
    pthread_mutex_lock(&master->mutex_lista_workers);
    bool find_by_fd(void* element) {
        return ((worker_t*)element)->fd == fd;
    }
    worker_t* removed_worker = list_remove_by_condition(master->workers, find_by_fd);
    pthread_mutex_unlock(&master->mutex_lista_workers);

    if (removed_worker) {
        loggear_warning(logger, "Worker %s (FD: %d) eliminado.", removed_worker->id, removed_worker->fd);
        
        // Si el worker estaba ocupado, la query debe volver a pendientes.
        if (removed_worker->state == WORKER_STATE_EXECUTING || removed_worker->state == WORKER_STATE_PREEMPTING) {
            pthread_mutex_lock(&master->mutex_lista_exec);
            pthread_mutex_lock(&master->mutex_lista_pendientes);
            
            qc_t* orphaned_qc = master_find_qc_by_id(removed_worker->current_qid);
            if (orphaned_qc) {
                list_remove_element(master->exec, orphaned_qc);
                orphaned_qc->status = QUERY_PENDING;
                list_add(master->pendientes, orphaned_qc);
                loggear_warning(logger, "Query %d que ejecutaba el worker desconectado ha vuelto a pendientes.", orphaned_qc->query_id);
            }

            pthread_mutex_unlock(&master->mutex_lista_pendientes);
            pthread_mutex_unlock(&master->mutex_lista_exec);
        }
        free(removed_worker);
    }
}

worker_t* master_find_worker_by_fd(int fd) {
    pthread_mutex_lock(&master->mutex_lista_workers);
    
    t_list_iterator* it = list_iterator_create(master->workers);
    worker_t* found = NULL;
    while(list_iterator_has_next(it)) {
        worker_t* current = list_iterator_next(it);
        if (current->fd == fd) {
            found = current;
            break;
        }
    }
    list_iterator_destroy(it);
    
    pthread_mutex_unlock(&master->mutex_lista_workers);
    return found;
}

worker_t* master_find_worker_by_qid(int qid) {
    t_list_iterator* it = list_iterator_create(master->workers);
    worker_t* found = NULL;
    while(list_iterator_has_next(it)) {
        worker_t* current = list_iterator_next(it);
        if (current->current_qid == qid) {
            found = current;
            break;
        }
    }
    list_iterator_destroy(it);
    return found;
}

worker_t* master_get_free_worker() {
    t_list_iterator* it = list_iterator_create(master->workers);
    worker_t* found = NULL;
    while(list_iterator_has_next(it)) {
        worker_t* current = list_iterator_next(it);
        if (current->state == WORKER_STATE_FREE) {  // Estado robusto
            found = current;
            break;
        }
    }
    list_iterator_destroy(it);
    return found;
}

// --- Gestión de QCs/Queries ---

void master_add_pending_qc(qc_t* qc) {
    pthread_mutex_lock(&master->mutex_lista_pendientes);
    list_add(master->pendientes, qc);
    pthread_mutex_unlock(&master->mutex_lista_pendientes);
}

qc_t* master_find_qc_by_id(int query_id) {
    qc_t* found_qc = NULL;

    bool find_by_id(void* element) {
        return ((qc_t*)element)->query_id == query_id;
    }

    // Buscar en exec
    pthread_mutex_lock(&master->mutex_lista_exec);
    found_qc = list_find(master->exec, find_by_id);
    pthread_mutex_unlock(&master->mutex_lista_exec);
    if (found_qc) return found_qc;

    // Buscar en pendientes
    pthread_mutex_lock(&master->mutex_lista_pendientes);
    found_qc = list_find(master->pendientes, find_by_id);
    pthread_mutex_unlock(&master->mutex_lista_pendientes);
    if (found_qc) return found_qc;

    // Buscar en pausadas
    pthread_mutex_lock(&master->mutex_lista_pausadas);
    found_qc = list_find(master->pausadas, find_by_id);
    pthread_mutex_unlock(&master->mutex_lista_pausadas);
    
    return found_qc;
}

void master_assign_query_to_worker(worker_t* worker, qc_t* qc) {
    worker->state = WORKER_STATE_EXECUTING;  // Estado robusto
    worker->current_qid = qc->query_id;
    worker->last_activity = time(NULL);

    loggear_info(logger, "Worker %s asignado a Query %d. Estado: %s",
                worker->id, qc->query_id, worker_state_to_string(worker->state));
}

void master_worker_finished_query(worker_t* worker) {
    loggear_info(logger, "Worker %s terminó Query %d. Estado: %s -> FREE",
                worker->id, worker->current_qid, worker_state_to_string(worker->state));

    worker->state = WORKER_STATE_FREE;
    worker->current_qid = -1;
    worker->last_activity = time(NULL);
}

int master_worker_count() {
    pthread_mutex_lock(&master->mutex_lista_workers);
    int count = list_size(master->workers);
    pthread_mutex_unlock(&master->mutex_lista_workers);
    return count;
}
