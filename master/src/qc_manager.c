#include "qc_manager.h"

void atender_qc_manager(thread_args_t* args) {
    // obtengo los datos y libero args
    int fd = *(args->client_fd);
    master_t* master = args->master; // EL MASTER NO SE LIBERA, SOLO EL HILO MAIN PUEDE MATARLO
    free(args->client_fd);
    free(args);

    while (1)
    {
        t_package* package =  recv_package(fd);
        switch (package->opcode)
        {
        case EJECUTAR_QUERY:
            // TODO : Ejecutar query
            char* path_query = buffer_read_string(package->buffer);
            int32_t prioridad = buffer_read_int32(package->buffer);
            
            worker_t* worker = master->new_query(path_query, prioridad);

            if (worker == NULL) {
                log_info(master->logger, "## No hay workers libres. La Query %s con prioridad %d queda en espera.", path_query, prioridad);
                break;
            }

            t_buffer* buffer = buffer_create(0);
            buffer_add_string(buffer, path_query);
            buffer_add_int32(buffer, prioridad);

            create_package(ASIGNAR_QUERY, buffer);

            send_package(worker->fd, package);

            break;

        default:
            break;
        }

        destroy_package(package);
    }
    

}


