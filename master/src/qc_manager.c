#include "qc_manager.h"

void atender_qc_manager(thread_args_t* args) {
    // obtengo los datos y libero args
    int fd = *(args->client_fd);
    master_t* master = args->master;
    free(args->client_fd);
    free(args);

    while (1)
    {
        t_package* package =  recv_package(fd);
        switch (package->opcode)
        {
        case EJECUTAR_QUERY:
            // TODO : Ejecutar query
            /* code */
            break;

        default:
            break;
        }

        destroy_package(package);
    }
    

}