#include "worker_handler.h"
#include "main.h"

command_entry_t command_table[] = {
    { "CREATE", create_file },
    { "TRUNCATE", truncate_file },
    { "WRITE", write_to_file },
    { "READ", read_from_file },
    { "TAG", tag_file },
    { "FLUSH", flush_file },
    { "COMMIT", commit_file },
    { "END", end_file },
    { NULL, NULL }
};

void* send_ok_to_work(int worker_fd) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_STORAGE;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    t_package * paquete = create_package(INSTRUCTION_EXECUTED_CORRECTLY, buffer);
    send_package(worker_fd, paquete);
    destroy_package(paquete);
    return NULL;
}

void* send_error_to_work(int worker_fd) {
    t_buffer* buffer = buffer_create(0);
    t_modulo modulo = MODULO_STORAGE;
    buffer_add(buffer, &modulo, sizeof(t_modulo));
    t_package * paquete = create_package(ERROR_EXECUTING_INSTRUCTION, buffer);
    send_package(worker_fd, paquete);
    destroy_package(paquete);
    return NULL;
}

void* worker_handler(void* args){
    worker_args_t* worker_args = (worker_args_t*) args;
    int worker_fd = *worker_args->worker_fd;
    t_nuevo_cliente* cliente = worker_args->cliente;

    free(worker_args->worker_fd);
    free(worker_args);
    
    char* instruction = buffer_read_string(cliente->payload);
    char* argument = buffer_read_string(cliente->payload);

    bool found = false;
    bool result = false;

    for (int i = 0; command_table[i].command != NULL; i++) {
        if (strcmp(instruction, command_table[i].command) == 0) {
            result = command_table[i].handler(argument, worker_fd);
            found = true;
            break;
        }
    }

    if (found){
        if (result)
            send_ok_to_work(worker_fd);
        else
            send_error_to_work(worker_fd);
    }else{
        //Log de error
        //send_error_to_work(worker_fd);
    }

    free(instruction);
    free(argument);
    eliminar_nuevo_cliente(cliente);
    return NULL;
}

bool create_file(const char* operands, int worker_fd) {
    FILE* file = fopen(operands, "w");
    if (!file) {
        return false;
    }
    fclose(file);
    return true;
}

bool truncate_file(const char* operands, int worker_fd) {
    //TO DO: TRUNCATE FILE
    return true;
}

bool write_to_file(const char* operands, int worker_fd) {
    // TO DO: WRITE FILE
    return true;
}

bool read_from_file(const char* operands, int worker_fd) {
    //TO DO: READ FILE
    return true;
}

bool tag_file(const char* operands, int worker_fd) {
    //TO DO: TAG FILE
    return true;
}

bool flush_file(const char* operands, int worker_fd) {
    //TO DO: FLUSH FILE
    return true;
}

bool commit_file(const char* operands, int worker_fd) {
    //TO DO: COMMIT FILE
    return true;
}

bool end_file(const char* operands, int worker_fd) {
    //TO DO: END FILE
    return true;
}