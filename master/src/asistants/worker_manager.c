#include "worker_manager.h"

static void enviar_lectura(worker_t* worker,char* file_tag,char* lectura);

void* atender_worker(void* args) {
    worker_t* worker = (worker_t*) args;
    if (worker == NULL) {
        return NULL;
    }

    master_worker_connected(worker);
    
    sem_wait(&worker->inicializado); // Espera canal de interrupciones

    bool conectado = true;
    while (conectado) {
        t_package* paquete = recv_package(*(worker->fd_principal));
        if (paquete == NULL) {
            master_worker_disconnected(worker);
            break;
        }

        switch (paquete->opcode) {
            case QUERY_READ: {
                char* file_tag = buffer_read_string(paquete->buffer);
                char* lectura = buffer_read_string(paquete->buffer);
                enviar_lectura(worker, file_tag ,lectura);
                
                free(file_tag);
                free(lectura);
                destroy_package(paquete);
                break;
            }

            case END_QUERY: {
                char* motivo = buffer_read_string(paquete->buffer);
                master_worker_end(worker, motivo);
                free(motivo);
                destroy_package(paquete);
                break;
            }

            case WORKER_INTERRUPT: {
                int pc = buffer_read_int32(paquete->buffer);
                char* motivo = buffer_read_string(paquete->buffer);
                master_worker_interrupted(worker,pc, motivo);
                free(motivo);
                destroy_package(paquete);
                break;
            }

            case WORKER_DISCONNECTED: {
                char* mensaje = buffer_read_string(paquete->buffer);
                master_worker_disconnected(worker);
                free(mensaje);
                destroy_package(paquete);
                conectado = false;
                break;
            }

            default:
                destroy_package(paquete);
                loggear_warning(logger, "Peticion no reconocida. %d", paquete->opcode);
                break;
        }
    }

    worker_destroy(worker);
    return NULL;
}



static void enviar_lectura(worker_t* worker,char* file_tag,char* lectura){
    
    qc_t* qc = worker_get_query(worker);
    
    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer, file_tag);
    buffer_add_string(buffer, lectura);
    t_package* paquete = create_package(QUERY_READ, buffer);
    send_package(*(qc->fd), paquete);
    destroy_package(paquete);

    loggear_info(logger,"## Se envía un mensaje de lectura de la Query %d en el Worker %d al Query Control",qc->id,worker->id);
}