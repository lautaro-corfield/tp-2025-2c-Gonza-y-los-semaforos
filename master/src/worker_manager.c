#include "worker_manager.h"


void atender_worker_manager(thread_args_t* args) {
    int fd = *(args->client_fd);
    master_t* master = args->master;
    free(args->client_fd);
    free(args);

    while (1)
    {
        t_package* package =  recv_package(fd);
        switch (package->opcode)
        {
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