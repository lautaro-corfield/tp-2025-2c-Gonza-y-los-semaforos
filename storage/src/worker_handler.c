#include "worker_handler.h"
#include "main.h"

command_entry_t command_table[] = {
    { "CREATE", create_file_call },
    { "TRUNCATE", truncate_file_call },
    { "WRITE", write_to_file_call },
    { "READ", read_from_file_call },
    { "TAG", tag_file_call },
    { "FLUSH", flush_file_call },
    { "COMMIT", commit_file_call },
    { "DELETE", delete_file_call }
    { "END", end_file_call },
    { NULL, NULL }
};

void send_ok_to_worker(int worker_fd, op_code response_type, char* message) {
    t_buffer* buffer = buffer_create(0);
    if (message != NULL) {
        buffer_add_string(buffer, message);
    }

    t_package *paquete = create_package(response_type, buffer);
    send_package(worker_fd, paquete);
    destroy_package(paquete);
    return;
}

void send_error_to_worker(int worker_fd) {
    t_buffer* buffer = buffer_create(0);
    t_package * paquete = create_package(ERROR_EXECUTING_INSTRUCTION, buffer);
    send_package(worker_fd, paquete);
    destroy_package(paquete);
    return;
}

op_code get_response_type(const char* instruction) {
    if (strcmp(instruction, "WRITE") == 0) {
        return WRITE_CORRECTLY;
    } else if (strcmp(instruction, "READ") == 0) {
        return READ_CORRECTLY;
    }
    return INSTRUCTION_EXECUTED_CORRECTLY;
}

void handle_delay_by_operation(const char* instruction, int retardo_operacion, int retardo_acceso_bloque){
    if ((strcmp(instruction, "WRITE") == 0) || (strcmp(instruction, "READ") == 0)){
        sleep(retardo_acceso_bloque);
    }

    sleep(retardo_operacion);
}


void* worker_handler(void* args) {
    worker_args_t* worker_args = (worker_args_t*) args;

    int retardo_operacion = config_get_int_value(worker_args->config, KEY_RETARDO_OPERACION) / 1000; // Miliseconds
    int retardo_acceso_bloque = config_get_int_value(worker_args->config, KEY_RETARDO_ACCESO_BLOQUE) / 1000; // Miliseconds
    int worker_fd = worker_args->worker_fd;
    free(worker_args);

    while (true) {
        t_package* paquete = recv_package(worker_fd);
        if (paquete == NULL) {
            break;
        }

        t_modulo modulo;
        buffer_read(paquete->buffer, &modulo, sizeof(t_modulo));

        char* instruction = buffer_read_string(paquete->buffer);
        char* argument = buffer_read_string(paquete->buffer);

        args_operation_t args_op = {0};
        args_op.worker_fd = worker_fd;
        args_op.operandos = argument;
        args_op.data_to_send = NULL;

        bool found = false;
        bool result = false;
        op_code response_type = INSTRUCTION_EXECUTED_CORRECTLY;

        for (int i = 0; command_table[i].command != NULL; i++) {
            if (strcmp(instruction, command_table[i].command) == 0) {
                result = command_table[i].handler(&args_op);
                found = true;
                handle_delay_by_operation(instruction, retardo_operacion, retardo_acceso_bloque);
                response_type = get_response_type(instruction);
                break;
            }
        }

        if (found && result) {
            send_ok_to_worker(worker_fd, response_type, args_op.data_to_send);
        } else {
            send_error_to_worker(worker_fd);
        }

        free(instruction);
        free(argument);
        destroy_package(paquete);
    }

    return NULL;
}


bool create_file_call(args_operation_t* args) {
    //TO DO: CREATE FILE
    FILE* file = fopen(args->operandos, "w");
    if (!file) {
        //return false;
    }
    fclose(file);
    return true;
}

bool truncate_file_call(args_operation_t* args) {
    // TO DO: TRUNCATE FILE
    return true;
}

bool write_to_file_call(args_operation_t* args) {
    // TO DO: WRITE TO FILE
    char* content = "write_to_file";

    args->data_to_send = content;
    return true;
}

bool read_from_file_call(args_operation_t* args) {
    //TO DO: READ FILE
    char* content = "read_from_file";

    args->data_to_send = content;

    return true;
}

bool tag_file_call(args_operation_t* args) {
    //TO DO: TAG FILE
    return true;
}

bool flush_file_call(args_operation_t* args) {
    //TO DO: FLUSH FILE
    return true;
}

bool commit_file_call(args_operation_t* args) {
    //TO DO: COMMIT FILE
    return true;
}

bool delete_file_call(args_operation_t* args) {
    //TO DO: DELETE FILE
    return true;
}

bool end_file_call(args_operation_t* args) {
    //TO DO: END FILE
    return true;
}

