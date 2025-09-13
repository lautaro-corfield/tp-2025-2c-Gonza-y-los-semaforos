#include "qc_manager.h"

void atender_qc_manager(thread_args_t* args) {
    
    //int* fd = args->client_fd; 
    t_nuevo_cliente* cliente = args->cliente;
    
    char* path_query = buffer_read_string(cliente->payload);
    int32_t prioridad = buffer_read_int32(cliente->payload);

    // Logeamos para ver que llego bien - Segimos en Checkpoint 2
    
    loggear_info(logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %d - Id asignado: %d. Nivel multiprocesamiento %d", path_query, prioridad,0,0);

    // TODO : Implementar la lógica de atención al Query Control
    // worker_t* worker = master->new_query(fd, path_query, prioridad);

    destroy_thread_args(args);
    return;

}


