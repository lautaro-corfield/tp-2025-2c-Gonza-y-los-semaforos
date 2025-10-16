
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
                    destroy_package(paquete);

                    t_buffer* buffer = buffer_create(0);
                    buffer_add_string(buffer,lectura);
                    
                    t_package* paquete = create_package(QUERY_READ,buffer);
                    
                    send_package(qc->fd,paquete);
                    destroy_package(paquete);
                    free(lectura);

                    loggear_info(logger,"## Se envía un mensaje de lectura de la Query %d en el Worker %d al Query Control",qc->id,worker->id);

                    break;

                case END_QUERY:
                    char * motivo = buffer_read_string(paquete->payload);
                    destroy_package(paquete);

                    terminar_query(qc, motivo);

                    free(motivo);
                    
                    logger_info(logger,"## Se terminó la Query %d en el Worker %d",qc->id,worker->id);
                    
                    escuchar = false;

                    break;

                case WORKER_INTERRUPT:
                    char * motivo = buffer_read_string(paquete->payload);
                    destroy_package(paquete);

                    if (strcmp(motivo,"DESCONEXION") == 0)
                    {
                        exit(qc);
                    } else if (strcmp(motivo,"PRIORIDAD") == 0)
                    {
                        ready(qc);
                    }
                    
                    escuchar = false;
                    
                    loggear_info("## Se desaloja la Query %d (%d) del Worker %d - Motivo: %s",qc->id,qc->prioridad,worker->id,motivo);
                    
                    free(motivo);

                    break;
                
                case WORKER_DISCONNECTED:
                    char * mensaje = "[ERROR] Worker asignado desconectado.";
                    destroy_package(paquete);

                    t_buffer* buffer = buffer_create(0);
                    buffer_add_string(buffer,mensaje);
                    
                    t_package* paquete = create_package(END_QUERY,buffer);
                    send_package(qc->fd,paquete);
                    destroy_package(paquete);

                    
                    master_unregister_worker(worker);

                    loggear_info(logger,"## Se desconecta el Worker %d - Se finaliza la Query %d - Cantidad total de Workers: %d",worker->id,qc->id,master_worker_count());

                    conectado = false;
                    escuchar = false;

                    break;

                default:
                    destroy_package(paquete);

                    loggear_warning(logger,"Peticion no reconocida.")
                    break;
            }
        }

    }
    

    qc_t* qc = worker_destroy(worker);
    if (qc != NULL)
    {
        loggear_warning(logger,"Se destruyo la estructura administrativa Worquer y se retorno la Query ID: %d",qc->id);
    }
    
    return NULL;
}


qc_t* siguiente_qc_a_ejecutar(worker_t* worker){
    // Interaccion con Master par asignacion de QC a ejecutar
    qc_t* qc = exec(worker);

    // Notificacion al WORKER
    t_buffer* buffer = buffer_create(0);
    buffer_add_int32(buffer,qc->pc);
    buffer_add_string(buffer,qc->path);

    t_package* paquete = create_package(QUERY_REQUEST,buffer);
    send_package(worker->fd,paquete);
    destroy_package(paquete);

    return qc;
}

void terminar_query(qc_t* qc, char* motivo){
    // Interaccion con Master para desalojos de QC y liberacion del WORKER-
    exit(qc);

    // Notificacion al QC
    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer,motivo);
    
    t_package* paquete = create_package(END_QUERY,buffer);
    send_package(qc->fd,paquete);
    destroy_package(paquete);

}


