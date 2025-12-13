#include "master.h"
#include "globals.h"
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

extern t_logger* logger; // Logger global, definido en main.c

// --- Forward Declarations de helpers internos ---
static void remove_qc_from_list(t_list* list, qc_t* qc);
static void remove_worker_from_list(t_list* list, worker_t* worker);
static void master_enviar_query(qc_t* qc, worker_t* worker);
static worker_t* master_obtener_worker_libre(void);

// --- Gestión de Estructuras del Master ---

master_t* master_create(char * tipo_planificador, int aging_time) {
    master = malloc(sizeof(master_t));
    master->aging_time = aging_time;

    pthread_mutex_init(&master->mutex_lista_pending, NULL);
    master->workers_pending = list_create();

    pthread_mutex_init(&master->mutex_lista_workers, NULL);
    master->workers = list_create();
    master->workers_libres = list_create();

    pthread_mutex_init(&master->mutex_lista_queries, NULL);
    master->queries = list_create();
    master->ready = list_create();
    master->exec = list_create();
    master->exit = list_create();
    
    pthread_mutex_init(&master->mutex_interruptions, NULL);
    master->interruptions = list_create();

    pthread_mutex_init(&master->mutex_next_query_id, NULL);
    master->next_query_id = 0;

    if (strcmp(tipo_planificador, "PRIORIDADES") == 0) {
        master->next_query = next_query_prioridades;
        master->planificador = PLANIFICADOR_PRIORIDADES;
    } else if (strcmp(tipo_planificador, "FIFO") == 0) {
        master->next_query = next_query_fifo;
        master->planificador = PLANIFICADOR_FIFO;
    } else {
        master->next_query = next_query_fifo;
        master->planificador = PLANIFICADOR_FIFO;
    }

    return master;
}

void wrapper_master_destroy(void* elem) {
    qc_t * qc = worker_destroy((worker_t*) elem);
    qc_destroy(qc);
}

void wrapper_qc_destroy(void* elem) {
    qc_destroy((qc_t*) elem);
}

void master_destroy() {
    pthread_mutex_destroy(&master->mutex_lista_workers);
    list_destroy_and_destroy_elements(master->workers, wrapper_master_destroy);
    list_destroy(master->workers_libres);

    
    pthread_mutex_destroy(&master->mutex_lista_queries);
    list_destroy_and_destroy_elements(master->queries, wrapper_qc_destroy);
    list_destroy(master->ready);
    list_destroy(master->exec);
    list_destroy(master->exit);

    pthread_mutex_destroy(&master->mutex_lista_pending);
    list_destroy_and_destroy_elements(master->interruptions,free);

    pthread_mutex_destroy(&master->mutex_next_query_id);

    free(master);
}


qc_t* next_query_fifo(){
    qc_t* next = list_is_empty(master->ready) ? NULL : list_remove(master->ready, 0);
    return next;
}

qc_t* next_query_prioridades(){
    int ready_count = list_size(master->ready);
    if (ready_count == 0) {
        pthread_mutex_unlock(&master->mutex_lista_queries);
        return NULL;
    }

    qc_t* mejor = list_get(master->ready, 0);
    for (int i = 1; i < ready_count; i++) {
        qc_t* candidata = list_get(master->ready, i);
        if (qc_get_prioridad(candidata) < qc_get_prioridad(mejor)) {
            mejor = candidata;
        }
    }

    remove_qc_from_list(master->ready, mejor);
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

int master_aging_time(){
    return master->aging_time;
}


// --- Gestión de Workers ---

void master_worker_connected(worker_t* worker){
    pthread_mutex_lock(&master->mutex_lista_pending);
    list_add(master->workers_pending, worker);
    pthread_mutex_unlock(&master->mutex_lista_pending);
}

worker_t* master_get_pending_worker(int worker_id) {
    worker_t* worker = NULL;
    pthread_mutex_lock(&master->mutex_lista_pending);
    int cantidad = list_size(master->workers_pending);
    for (int i = 0; i < cantidad; i++) {
        worker_t* candidato = list_get(master->workers_pending, i);
        if (candidato != NULL && candidato->id == worker_id) {
            worker = candidato;
            break;
        }
    }
    remove_worker_from_list(master->workers_pending, worker);
    pthread_mutex_unlock(&master->mutex_lista_pending);
    return worker;
}

void master_register_worker(worker_t* worker) {
    if (worker == NULL) return;
    
    pthread_mutex_lock(&master->mutex_lista_pending);
    remove_worker_from_list(master->workers_pending, worker);
    pthread_mutex_unlock(&master->mutex_lista_pending);
    
    pthread_mutex_lock(&master->mutex_lista_workers);
    list_add(master->workers, worker);

    sem_post(&worker->inicializado); //Señal para que el worker manager empiece a operar

    pthread_mutex_lock(&master->mutex_lista_queries);
    qc_t* query = master->next_query();
    pthread_mutex_unlock(&master->mutex_lista_queries);

    if (query == NULL){        
        list_add(master->workers_libres, worker);
        pthread_mutex_unlock(&master->mutex_lista_workers);
        return;
    }
    pthread_mutex_unlock(&master->mutex_lista_workers);

    master_enviar_query(query, worker);

}

void master_worker_disconnected(worker_t* worker){
    if (worker == NULL) return;

    int qc_id = -1;

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    remove_worker_from_list(master->workers, worker);
    remove_worker_from_list(master->workers_libres, worker);

    qc_t* qc = worker_get_query(worker);
    worker_set_query(worker, NULL);

    if (qc != NULL) {
        qc_id = qc->id;
        qc_set_estado(qc, EXIT);
        qc_set_worker(qc, NULL);
        remove_qc_from_list(master->exec, qc);
        remove_qc_from_list(master->queries, qc);
        list_add(master->exit, qc);
    }

    pthread_mutex_unlock(&master->mutex_lista_queries);
    pthread_mutex_unlock(&master->mutex_lista_workers);

    loggear_warning(
        logger, 
        "## Se desconecta el Worker %d - Se finaliza la Query %d - Cantidad total de Workers: %d", 
        worker->id,
        qc_id,
        master_worker_count()
    );

    if (qc != NULL) {
        t_buffer* buffer = buffer_create(0);
        buffer_add_string(buffer, "DESCONEXION DEL WORKER");
        t_package* paquete = create_package(END_QUERY, buffer);
        send_package(*(qc->fd), paquete);
        destroy_package(paquete);
    }
    
}


// -- "Metodos" publicos

bool master_age_query(qc_t* qc){
    if (qc == NULL) return true;

    int prioridad_anterior = qc_age(qc);
    int prioridad_actual = qc_get_prioridad(qc);
    loggear_info(logger,"##%d Cambio de prioridad: %d - %d",qc->id,prioridad_anterior,prioridad_actual);

    qc_t* victima = master_obtener_victima(qc);
    
    if (victima != NULL && victima->worker_asignado != NULL) {
        request_interrupt(victima->worker_asignado, "PRIORIDAD");
        return true;
    }

    return false;
}

void request_interrupt(worker_t* worker, const char* motivo) {

    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer, motivo);
    t_package* paquete = create_package(WORKER_INTERRUPT, buffer);
    int sent = send_package(*(worker->fd_interruptor), paquete);
    destroy_package(paquete);

    if (sent < 0) {
        loggear_warning(logger,"## Falló el envío de la interrupción al Worker %d",worker->id);
        //master_clear_interrupt(worker);
        return;
    }

    loggear_info(logger,"## Se solicita interrupción al Worker %d - Motivo: %s",worker->id,motivo);

}

void master_new_query(qc_t* qc) {
    if (qc == NULL) return;

    pthread_mutex_lock(&master->mutex_next_query_id);
    qc->id = master->next_query_id++;
    pthread_mutex_unlock(&master->mutex_next_query_id);

    pthread_mutex_lock(&master->mutex_lista_queries);
    qc_set_estado(qc, READY);
    list_add(master->queries, qc);
    list_add(master->ready, qc);
    pthread_mutex_unlock(&master->mutex_lista_queries);


    worker_t* worker_libre = master_obtener_worker_libre();

    if (worker_libre != NULL) {
        master_enviar_query(qc, worker_libre);
    } else if (master->planificador == PLANIFICADOR_PRIORIDADES) {
        
        qc_t* victima = master_obtener_victima(qc);
        if (victima != NULL && victima->worker_asignado != NULL) {
            request_interrupt(victima->worker_asignado, "PRIORIDAD");
        } else {
            if (qc_get_prioridad(qc) > 0)
            {
                pthread_t thread;
                pthread_create(&thread,NULL,aging,qc);
                pthread_detach(thread);
            }
        }
    }
}


// -- "Metodos" Worker

qc_t* master_obtener_victima(qc_t* nueva) {

    if (nueva == NULL) return NULL;

    qc_t* victima = NULL;

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    int exec_count = list_size(master->exec);
    for (int i = 0; i < exec_count; i++) {
        qc_t* candidata = list_get(master->exec, i);
        if (candidata == NULL) continue;
        
        if (victima == NULL || qc_get_prioridad(candidata) > qc_get_prioridad(victima)) {
            victima = candidata;
        }
    }
    
    if (victima == NULL || qc_get_prioridad(victima) <= qc_get_prioridad(nueva)) {
        pthread_mutex_unlock(&master->mutex_lista_queries);
        pthread_mutex_unlock(&master->mutex_lista_workers);
        return NULL;
    }

    remove_qc_from_list(master->exec, victima);
    qc_set_estado(victima, INTERRUPTED);

    //remove_qc_from_list(master->ready, nueva); //No setteo estado por que por mas que este esperando sigue en ready

    master_create_interrupt(victima, nueva);

    pthread_mutex_unlock(&master->mutex_lista_queries);
    pthread_mutex_unlock(&master->mutex_lista_workers);

    return victima;
}

void master_worker_end(worker_t* worker, char* motivo){
    if (worker == NULL) return;

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    
    qc_t* qc_terminada = worker_return_query(worker); //Sealoja a la qc del worker
    
    // QC cambia de EXEC <-> EXIT
    qc_set_estado(qc_terminada, EXIT);
    qc_set_worker(qc_terminada, NULL);
    remove_qc_from_list(master->exec, qc_terminada);
    remove_qc_from_list(master->queries, qc_terminada); // Tambien se elimina de lista de QC Activas o en MP
    list_add(master->exit, qc_terminada);

    qc_t* nueva = master->next_query();
    
    if (nueva != NULL) {
        worker_set_query(worker, nueva);
        qc_set_worker(nueva, worker);

        // QC cambia de Ready <-> EXEC
        list_add(master->exec, nueva);
        remove_qc_from_list(master->ready, nueva);

        qc_set_estado(nueva, EXEC);

    } else {
        worker_set_query(worker, NULL);
        list_add(master->workers_libres, worker);
    }
    
    pthread_mutex_unlock(&master->mutex_lista_workers);
    pthread_mutex_unlock(&master->mutex_lista_queries);

    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer, motivo);

    t_package* paquete = create_package(END_QUERY, buffer);
    
    send_package(*(qc_terminada->fd), paquete);
    destroy_package(paquete);

    loggear_info(logger,"## Se terminó la Query %d en el Worker %d",qc_terminada->id,worker->id);

    if (nueva != NULL)
    {
        t_buffer* buffer = buffer_create(0);
        buffer_add_string(buffer, nueva->nombre_archivo);
        buffer_add_int32(buffer, nueva->pc);
        buffer_add_int32(buffer, nueva->id);

        
        t_package* paquete_exec = create_package(QUERY_REQUEST, buffer);
        send_package(*(worker->fd_principal), paquete_exec);
        destroy_package(paquete_exec);
    
        loggear_info(logger,"## Se envía la Query %d (%d) al Worker %d",nueva->id,qc_get_prioridad(nueva),worker->id);
    }

}

void master_worker_interrupted(worker_t* worker,int pc, char* motivo){
    if (worker == NULL) return;

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    interrupt_t* interrupt = master_get_interrupt(worker);

    if (interrupt == NULL){ //Aca hay dos opciones: Priorizamos a la ejecucion actual o evaluamos prioridades. Actual: EXEC
        pthread_mutex_unlock(&master->mutex_lista_queries);
        pthread_mutex_unlock(&master->mutex_lista_workers);
        qc_t* qc_actual = worker_get_query(worker);
        if (qc_actual != NULL){
            loggear_warning(logger,"## No se encontró interrupción para el Worker %d - QC Actual %d vuelve a ejecución",worker->id,qc_actual->id);
            qc_set_pc(qc_actual, pc);
        
            loggear_info(logger,"## Se envía la Query %d (%d) al Worker %d",qc_actual->id,qc_get_prioridad(qc_actual),worker->id);
            t_buffer* buffer = buffer_create(0);
            buffer_add_string(buffer, qc_actual->nombre_archivo);
            buffer_add_int32(buffer, qc_actual->pc);
            buffer_add_int32(buffer, qc_actual->id);
            
            t_package* paquete = create_package(QUERY_REQUEST, buffer);
            send_package(*(worker->fd_principal), paquete);
            destroy_package(paquete);
        
        } else {
            loggear_warning(logger,"## No se encontró interrupción para el Worker %d - Sin QC Actual. Worker libre",worker->id);
        }
        return;
    }

    qc_t* qc_desalojada = interrupt->query_victima;
    qc_t* nueva = interrupt->query_solicitante;
    free(interrupt);
        
    bool nueva_qc_a_ejecutar = false;
    
    if (strcmp(motivo, "PRIORIDAD") == 0){
        qc_set_estado(qc_desalojada, READY);
        qc_set_pc(qc_desalojada, pc);
        qc_set_worker(qc_desalojada, NULL);
        
        pthread_t thread;
        pthread_create(&thread,NULL,aging,qc_desalojada);
        pthread_detach(thread);
        
        list_add(master->ready, qc_desalojada);

        qc_set_estado(nueva, EXEC);
        qc_set_worker(nueva, worker);

        
        remove_qc_from_list(master->ready, nueva);
        list_add(master->exec, nueva);
        
        worker_set_query(worker, nueva);
        
        nueva_qc_a_ejecutar = true;

    } else if (strcmp(motivo,"DESCONEXION") == 0){
        qc_set_estado(qc_desalojada, EXIT);
        qc_set_worker(qc_desalojada, NULL);
        
        remove_qc_from_list(master->queries, qc_desalojada);
        list_add(master->exit, qc_desalojada);
        
        nueva = master->next_query();
        
        if (nueva != NULL)
        {
            qc_set_estado(nueva, EXEC);
            qc_set_worker(nueva, worker);
            list_add(master->exec, nueva);
            
            worker_set_query(worker, nueva);

            nueva_qc_a_ejecutar = true;
        } else {
            worker_set_query(worker, NULL);
            list_add(master->workers_libres, worker);
        }
        
    }
    
    pthread_mutex_unlock(&master->mutex_lista_workers);
    pthread_mutex_unlock(&master->mutex_lista_queries);
    
    loggear_info(logger,"## Se desaloja la Query %d (%d) del Worker %d - Motivo: %s",qc_desalojada->id,qc_get_prioridad(qc_desalojada),worker->id,motivo);
    
    if (nueva_qc_a_ejecutar){
        loggear_info(logger,"## Se envía la Query %d (%d) al Worker %d",nueva->id,qc_get_prioridad(nueva),worker->id);
        t_buffer* buffer = buffer_create(0);
        buffer_add_string(buffer, nueva->nombre_archivo);
        buffer_add_int32(buffer, nueva->pc);
        buffer_add_int32(buffer, nueva->id);
        
        t_package* paquete = create_package(QUERY_REQUEST, buffer);
        send_package(*(worker->fd_principal), paquete);
        destroy_package(paquete);
    }

}

// -- "Metodos" Interrupted
interrupt_t* create_interrupt(qc_t* qc_victima, qc_t* qc_solicitante){
    interrupt_t* interrupt = malloc(sizeof(interrupt_t));
    interrupt->query_victima = qc_victima;
    interrupt->query_solicitante = qc_solicitante;
    return interrupt;
}

void master_create_interrupt(qc_t* qc_victima, qc_t* qc_solicitante){
    interrupt_t* interrupt = create_interrupt(qc_victima, qc_solicitante);
    pthread_mutex_lock(&master->mutex_interruptions);
    list_add(master->interruptions, interrupt);
    pthread_mutex_unlock(&master->mutex_interruptions);
}

interrupt_t* master_get_interrupt(worker_t* worker){

    bool by_worker(void* element){
        interrupt_t* candidate = (interrupt_t*) element;
        return candidate->query_victima->worker_asignado == worker;
    }

    pthread_mutex_lock(&master->mutex_interruptions);

    interrupt_t* interruption = list_remove_by_condition(master->interruptions,by_worker);

    pthread_mutex_unlock(&master->mutex_interruptions);
    return interruption;
}

// -- "Metodos" QC

void master_qc_disconnected(qc_t* qc) {
    if (qc == NULL) return;

    worker_t* worker_asignado = NULL;
    bool debe_interrumpir = false;

    pthread_mutex_lock(&master->mutex_lista_queries);
    if (qc_get_estado(qc) == EXEC && qc_get_worker(qc) != NULL) { //Se desconecto QC en EXEC
        worker_asignado = qc_get_worker(qc); // EL worker no se DesAsigna hasta recibir la interrupcion.
        qc_set_estado(qc, INTERRUPTED);
        remove_qc_from_list(master->exec, qc);
        
        master_create_interrupt(qc, NULL);
        
        debe_interrumpir = true;
    } else {
        qc_set_estado(qc, EXIT);
        remove_qc_from_list(master->queries, qc);
        remove_qc_from_list(master->ready, qc);
        list_add(master->exit, qc);
    }
    pthread_mutex_unlock(&master->mutex_lista_queries);

    if (debe_interrumpir) {
        request_interrupt(worker_asignado, "DESCONEXION");
    }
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

static worker_t* master_obtener_worker_libre(void) {
    worker_t* worker = NULL;
    pthread_mutex_lock(&master->mutex_lista_workers);
    if (!list_is_empty(master->workers_libres)) {
        worker = list_remove(master->workers_libres, 0);
    }
    pthread_mutex_unlock(&master->mutex_lista_workers);
    return worker;
}

static void master_enviar_query(qc_t* qc, worker_t* worker) {
    if (qc == NULL || worker == NULL) return;

    int worker_fd = -1;
    int pc = qc_get_pc(qc);
    int qc_id = qc->id;
    int prioridad = qc_get_prioridad(qc);
    int worker_id = worker->id;

    pthread_mutex_lock(&master->mutex_lista_workers);
    pthread_mutex_lock(&master->mutex_lista_queries);

    remove_qc_from_list(master->ready, qc);

    qc_set_estado(qc, EXEC);
    qc_set_worker(qc, worker);
    worker_set_query(worker, qc);

    list_add(master->exec, qc);

    if (worker->fd_principal != NULL) {
        worker_fd = *(worker->fd_principal);
    }

    pthread_mutex_unlock(&master->mutex_lista_queries);
    pthread_mutex_unlock(&master->mutex_lista_workers);

    if (worker_fd < 0) {
        loggear_warning(logger,"No se pudo enviar la Query %d al Worker %d: FD inválido",qc_id,worker_id);
        return;
    }

    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer, qc->nombre_archivo ? qc->nombre_archivo : "");
    buffer_add_int32(buffer, pc);
    buffer_add_int32(buffer, qc->id);


    t_package* paquete = create_package(QUERY_REQUEST, buffer);
    int sent = send_package(worker_fd, paquete);
    destroy_package(paquete);

    if (sent < 0) {
        loggear_warning(logger,"Error al enviar la Query %d al Worker %d",qc_id,worker_id);
    } else {
        loggear_info(logger,"## Se envía la Query %d (%d) al Worker %d",qc_id,prioridad,worker_id);
    }
}
