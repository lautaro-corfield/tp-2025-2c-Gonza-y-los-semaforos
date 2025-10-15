
#include "worker_manager.h"

void * atender_worker(void* args) { // NO DEBE LIBERAR ESTRUCTURAS ADMINISTRATIVAS

    worker_t* worker = (worker_t*) args;

    sem_wait(worker->inicializado); //Se espera a la conexion del puerto interrupt

    master_register_worker(worker);
    
    bool escuchar = false;   
    bool conectado = true;
    

    while (conectado)
    {
        // Solicita al MASTER la siguiente QC a ejecutar
        // Debe mandarle si ID para que el Master pueda
        // Administrar las asignaciones que realizar
        qc_t * qc = siguiente_qc_a_ejecutar(worker);
        
        loggear_info(logger,"## Se envía la Query %d (%d) al Worker %d", qc->id, qc->prioridad, worker->id);

        escuchar = true;

        while (escuchar)
        {
            t_package* paquete = recv_package(worker->fd);
            
            if (paquete == NULL) //Se desconecto el WORKER
            {
                paquete = create_package(WORKER_DISCONNECTED,NULL);
            }

            switch (paquete->opcode){
                case QUERY_READ:
                    char * lectura = buffer_read_string(paquete->payload);
                    
                    t_buffer* buffer = buffer_create(0);
                    buffer_add_string(buffer,lectura);
                    
                    t_package* paquete = create_package(QUERY_READ,buffer);
                    
                    send_package(qc->fd,paquete);
                    destroy_package(paquete);
                    free(lectura);

                    loggear_info(logger,"## Se envía un mensaje de lectura de la Query <QUERY_ID> en el Worker <WORKER_ID> al Query Control");

                    break;

                case END_QUERY:
                    char * motivo = buffer_read_string(paquete->payload);
                    
                    t_buffer* buffer = buffer_create(0);
                    buffer_add_string(buffer,lectura);
                    
                    t_package* paquete = create_package(END_QUERY,buffer);
                    
                    send_package(qc->fd,paquete);
                    destroy_package(paquete);
                    free(lectura);

                    exit_query(qc->id);
                    escuchar = false;

                    logger_info(logger,"## Se terminó la Query <QUERY_ID> en el Worker <WORKER_ID>");

                    break;

                case WORKER_INTERRUPT:
                    char * motivo = buffer_read_string(paquete->payload);

                    free(motivo);
                    
                    escuchar = false;
                    
                    loggear_info("## Se desaloja la Query %d (%d) del Worker %d - Motivo: %s",qc->id,qc->prioridad,worker->id,motivo);
                    
                    break;
                
                case WORKER_DISCONNECTED:
                    char * mensaje = "[ERROR] Worker asignado desconectado.";

                    t_buffer* buffer = buffer_create(0);
                    buffer_add_string(buffer,mensaje);
                    
                    t_package* paquete = create_package(END_QUERY,buffer);
                    send_package(qc->fd,paquete);
                    destroy_package(paquete);

                    master_unregister_worker(worker->id);

                    conectado = false;
                    escuchar = false;

                    break;

                default:
                    log_warning(logger,"Peticion no reconocida.")
                    break;
            }
        }
        

    }
    
    worker_destroy(worker);


    return NULL;
}
