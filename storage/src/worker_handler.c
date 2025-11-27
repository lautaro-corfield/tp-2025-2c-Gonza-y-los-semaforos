#include "worker_handler.h"
#include "main.h"

command_entry_t command_table[] = {
    { CREATE, create_file_call },
    { TRUNCATE, truncate_file_call },
    { WRITE, write_to_file_call },
    { READ, read_from_file_call },
    { TAG, tag_file_call },
    { FLUSH, flush_file_call },
    { COMMIT, commit_file_call },
    { DELETE, delete_file_call }
};

void send_required_frames(int worker_fd, char* data, t_list* numero_bloques) {
    t_buffer* buffer = buffer_create(0);
    buffer_add_string(buffer, data);

    for (int i = 0; i < list_size(numero_bloques); i++){
        buffer_add_string(buffer, list_get(numero_bloques, i));
    }

    t_package *paquete = create_package(REQUIRED_FRAMES, buffer);
    send_package(worker_fd, paquete);
    destroy_package(paquete);
    return;
}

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
    return OP_OK;
}

void* worker_handler(void* args) {
    worker_args_t* worker_args = (worker_args_t*) args;

    int worker_fd = worker_args->worker_fd;
    free(worker_args);

    while (true) {
        t_package* paquete = recv_package(worker_fd);
        if (paquete == NULL) {
            break;
        }

        op_code instruccion = paquete->opcode;

        args_operation_t args_op = {0};
        args_op.worker_fd = worker_fd;

        bool found = false;
        bool result = false;
        op_code response_type = INSTRUCTION_EXECUTED_CORRECTLY;

        for (int i = 0; command_table[i].command != NULL; i++) {
            if (command_table[i].command == instruccion) {
                result = command_table[i].handler(&args_op);
                found = true;
                break;
            }
        }

        destroy_package(paquete);
    }

    return NULL;
}

bool create_file_call(args_operation_t* args) {    
    //TO DO: CREATE FILE
    t_buffer* buffer = buffer_create(0);

    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    sleep(filesystem->retardo_operacion);
    return true;
}

bool truncate_file_call(args_operation_t* args) {
    // TO DO: TRUNCATE FILE
    t_buffer* buffer = buffer_create(0);

    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);
    sleep(filesystem->retardo_operacion);
    return true;
}

bool write_to_file_call(args_operation_t* args) {
    // TO DO: WRITE TO FILE
    t_buffer* buffer = buffer_create(0);

    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    sleep(filesystem->retardo_operacion);
    return true;
}

bool read_from_file_call(args_operation_t* args) {
    int tam_bloque = filesystem->block_size;
    char* content = calloc(tam_bloque, sizeof(char));
    t_buffer* buffer = buffer_create(0);
    buffer_add(buffer, content, tam_bloque);
    free(content);
    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    sleep(filesystem->retardo_operacion);
    return true;
}

bool tag_file_call(args_operation_t* args) {
    //TO DO: TAG FILE

    t_buffer* buffer = buffer_create(0);

    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    sleep(filesystem->retardo_operacion);
    return true;
}

bool flush_file_call(args_operation_t* args) {
    //TO DO: FLUSH FILE
    t_buffer* buffer = buffer_create(0);

    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    sleep(filesystem->retardo_operacion);
    return true;
}

bool commit_file_call(args_operation_t* args) {
    //TO DO: COMMIT FILE

    t_buffer* buffer = buffer_create(0);

    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    sleep(filesystem->retardo_operacion);
    return true;
}

bool delete_file_call(args_operation_t* args) {
    //TO DO: DELETE FILE
    t_buffer* buffer = buffer_create(0);

    t_package *paquete = create_package(OP_OK, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);
    
    sleep(filesystem->retardo_operacion);
    return true;
}

