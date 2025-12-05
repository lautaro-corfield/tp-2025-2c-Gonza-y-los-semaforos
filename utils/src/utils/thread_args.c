#include "thread_args.h"

thread_args_t* create_thread_args(int* client_fd, t_nuevo_cliente* cliente) {

    thread_args_t* args = malloc(sizeof(thread_args_t));

    args->client_fd = client_fd;
    args->cliente = cliente;
    
    return args;
}

void destroy_thread_args(thread_args_t* args) {
    if (args != NULL) {
        liberar_conexion(*args->client_fd);
        free(args->client_fd); // Liberar el descriptor de socket
        
        eliminar_nuevo_cliente(args->cliente); // Liberar el payload del cliente
        free(args); // Liberar la estructura de argumentos del hilo
    }
}