#include "qc_manager.h"

void atender_qc_manager(thread_args_t* args) {
    t_nuevo_cliente* cliente = args->cliente;
    int client_fd = *args->client_fd;

    if (cliente->payload == NULL || cliente->payload->stream_size == 0) {
        loggear_warning(logger, "Query Control (fd: %d) se conectó sin datos de query.", client_fd);
        destroy_thread_args(args);
        close(client_fd);
        return;
    }

    char* path_query = buffer_read_string(cliente->payload);
    int32_t prioridad = buffer_read_int32(cliente->payload);

    loggear_info(logger, "## Recibida Query de QC (fd: %d): Path='%s', Prioridad=%d", 
                 client_fd, path_query, prioridad);

    // Se delega la query al planificador. La comunicación con el QC termina aquí.
    master->new_query(path_query, prioridad);

    // No hay respuesta que enviar en este modelo para el checkpoint

    free(path_query);
    destroy_thread_args(args);
    close(client_fd); // Cerramos la conexión ya que fue sincrónica
    loggear_info(logger, "Conexión con Query Control (fd: %d) finalizada.", client_fd);
}



