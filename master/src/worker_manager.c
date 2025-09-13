#include "worker_manager.h"


void * atender_worker_manager(void* args) {

    thread_args_t* args_local = (thread_args_t*) args;

    int* fd = args_local->client_fd;
    t_nuevo_cliente* cliente = args_local->cliente;
    
    int32_t worker_id = buffer_read_int32(cliente->payload);

    // Logeamos para ver que llego bien - Segimos en Checkpoint 2

    loggear_info(logger, "## Se conecta el Worker %d - Cantidad total de Workers: %d", worker_id,0);

    // TODO : Implementar la lógica de atención de Worker
    destroy_thread_args(args_local);
    return NULL;

    while (1)
    {
        t_package* package =  recv_package(*fd);
        switch (package->opcode){
            case LECTURA_WORKER:
                // TODO : Leer resultado de worker
                break;
            case FIN_EJECUCION:
                // TODO : Marcar worker como libre
                break;
                
            default:
                break;
        }

        destroy_package(package);
    }
    

}