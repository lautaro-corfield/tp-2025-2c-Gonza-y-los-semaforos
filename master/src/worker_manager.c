#include "worker_manager.h"
#include "master.h"
#include <utils/protocol.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>

// Declaración de una función de planificación (debería estar en master.c)
void planificar(); 

void * atender_worker_manager(void* args) {

    thread_args_t* args_local = (thread_args_t*) args;
    int worker_fd = *args_local->client_fd;
    t_nuevo_cliente* cliente = args_local->cliente;
    
    char* worker_id_str = buffer_read_string(cliente->payload);

    // 1. Registrar al nuevo worker con estados robustos
    worker_t* new_worker = malloc(sizeof(worker_t));
    new_worker->fd = worker_fd;
    new_worker->state = WORKER_STATE_FREE;  // Estado robusto
    new_worker->current_qid = -1;
    new_worker->last_activity = time(NULL);
    init_preemption_context(&new_worker->preempt_ctx);
    strncpy(new_worker->id, worker_id_str, sizeof(new_worker->id) - 1);
    
    master_register_worker(new_worker);
    loggear_info(logger, "## Se conecta el Worker %s (FD: %d) - Total: %d", new_worker->id, new_worker->fd, master_worker_count());

    free(worker_id_str);
    destroy_thread_args(args_local); // Liberamos los args iniciales, pero no el worker_t

    // 2. Intentar planificar por si hay queries pendientes
    planificar();

    // 3. Hacer el socket no bloqueante para no bloquear el hilo
    fcntl(worker_fd, F_SETFL, O_NONBLOCK);

    // 4. Bucle principal para atender los mensajes del worker con timeout
    while (1){
        // Verificar timeouts de preemption
        if (is_preemption_timeout(&new_worker->preempt_ctx)) {
            loggear_warning(logger, "Worker %s no respondió PREEMPT_ACK en %d segundos. Considerando timeout.",
                           new_worker->id, PREEMPT_TIMEOUT_SECONDS);
            new_worker->state = WORKER_STATE_TIMEOUT;
            // TODO: Manejar timeout (reenviar, desconectar, etc.)
            handle_worker_timeout(new_worker);
            break;
        }

        t_package* package = recv_package_nonblocking(worker_fd);

        if (package == NULL) {
            // En modo no bloqueante, NULL puede significar que no hay datos disponibles
            // Solo consideramos desconexión si hay un error real
            usleep(10000); // 10ms - pausa para no saturar CPU
            continue;
        }

        // Actualizar actividad del worker
        new_worker->last_activity = time(NULL);

        switch (package->opcode){
            case PREEMPT_ACK:
                loggear_info(logger, "Worker %s confirma PREEMPT_ACK. Estado: %s -> FREE.",
                           new_worker->id, worker_state_to_string(new_worker->state));

                // Limpiar contexto de preemption
                clear_preemption_timeout(&new_worker->preempt_ctx);

                // AQUÍ es donde movemos la query a pausadas (atomic operation)
                if (new_worker->current_qid != -1) {
                    qc_t* preempted_qc = master_find_qc_by_id(new_worker->current_qid);
                    if (preempted_qc) {
                        loggear_info(logger, "Moviendo Query %d a pausadas debido a preemption confirmada por Worker %s",
                                   preempted_qc->query_id, new_worker->id);

                        pthread_mutex_lock(&master->mutex_lista_exec);
                        pthread_mutex_lock(&master->mutex_lista_pausadas);

                        list_remove_element(master->exec, preempted_qc);
                        preempted_qc->status = QUERY_PAUSED;
                        list_add(master->pausadas, preempted_qc);

                        pthread_mutex_unlock(&master->mutex_lista_pausadas);
                        pthread_mutex_unlock(&master->mutex_lista_exec);
                    }
                }

                // Cambiar estado a libre
                new_worker->state = WORKER_STATE_FREE;
                master_worker_finished_query(new_worker);

                // Replanificar para asignar query prioritaria
                planificar();
                break;

            case PREEMPT_CONTEXT:
                // Worker envía contexto de ejecución durante preemption
                if (new_worker->current_qid != -1) {
                    qc_t* preempted_qc = master_find_qc_by_id(new_worker->current_qid);
                    if (preempted_qc && preempted_qc->execution_context) {
                        // Actualizar contexto de ejecución
                        buffer_read(package->buffer, &preempted_qc->execution_context->program_counter, sizeof(int));
                        buffer_read(package->buffer, &preempted_qc->execution_context->lines_processed, sizeof(int));

                        if (preempted_qc->execution_context->current_instruction) {
                            free(preempted_qc->execution_context->current_instruction);
                        }
                        preempted_qc->execution_context->current_instruction = buffer_read_string(package->buffer);

                        loggear_info(logger, "Worker %s envió contexto actualizado para Query %d (PC: %d, LP: %d, Instrucción: %s)",
                                   new_worker->id, preempted_qc->query_id,
                                   preempted_qc->execution_context->program_counter,
                                   preempted_qc->execution_context->lines_processed,
                                   preempted_qc->execution_context->current_instruction);
                    }
                }
                break;

            case QUERY_RESULT:
                loggear_info(logger, "Worker %s finalizó la query %d.", new_worker->id, new_worker->current_qid);
                // TODO: Procesar el resultado que viene en el payload del paquete
                master_worker_finished_query(new_worker);
                planificar(); // Worker libre, buscar nueva tarea
                break;
                
            default:
                loggear_warning(logger, "Opcode %d no manejado para el worker %s.", package->opcode, new_worker->id);
                break;
        }

        destroy_package(package);
    }

    return NULL;
}

// Maneja timeout de workers que no responden a preemption
void handle_worker_timeout(worker_t* worker) {
    loggear_warning(logger, "Manejando timeout del Worker %s. Estado: %s",
                   worker->id, worker_state_to_string(worker->state));

    // Limpiar contexto de preemption
    clear_preemption_timeout(&worker->preempt_ctx);

    // Si el worker estaba ejecutando una query, moverla de vuelta a pendientes
    if (worker->current_qid != -1) {
        qc_t* affected_query = master_find_qc_by_id(worker->current_qid);
        if (affected_query) {
            loggear_warning(logger, "Query %d será replanificada debido a timeout del Worker %s",
                           affected_query->query_id, worker->id);

            // Mover query de exec a pendientes
            pthread_mutex_lock(&master->mutex_lista_exec);
            pthread_mutex_lock(&master->mutex_lista_pendientes);

            list_remove_element(master->exec, affected_query);
            affected_query->status = QUERY_PENDING;
            list_add(master->pendientes, affected_query);

            pthread_mutex_unlock(&master->mutex_lista_pendientes);
            pthread_mutex_unlock(&master->mutex_lista_exec);
        }
    }

    // Marcar worker como desconectado y remover
    worker->state = WORKER_STATE_DISCONNECTED;
    master_unregister_worker(worker->fd);

    // Replanificar
    planificar();
}