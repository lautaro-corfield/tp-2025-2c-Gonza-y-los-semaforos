#include "worker_handler.h"
#include "main.h"

command_entry_t command_table[] = {
    { CREATE, create_file_call },
    { TRUNCATE, truncate_file_call },
    { WRITE, write_to_file_call },
    { READ, read_from_file_call },
    { TAG, tag_file_call },
    { COMMIT, commit_file_call },
    { DELETE, delete_tag_call }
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
    
    int worker_id = buffer_read_int32(worker_args->cliente->payload);
    buffer_destroy(worker_args->cliente->payload);
    free(worker_args->cliente);

    int worker_fd = worker_args->worker_fd;
    free(worker_args);

    pthread_mutex_lock(&mutex_workers);
    cantidad_workers++;
    loggear_info(logger, "##Se conecta el Worker %d, - Cantidad de Workers: %d",worker_id, cantidad_workers);
    pthread_mutex_unlock(&mutex_workers);

    while (true) {
        t_package* paquete = recv_package(worker_fd);
        if (paquete == NULL) {
            pthread_mutex_lock(&mutex_workers);
            cantidad_workers--;
            loggear_info(logger, "##Se desconecta el Worker %d, - Cantidad de Workers: %d",worker_id, cantidad_workers);
            pthread_mutex_unlock(&mutex_workers);
            break;
        }

        op_code instruccion = paquete->opcode;

        args_operation_t args_op = {0};
        args_op.worker_fd = worker_fd;
        args_op.buffer = paquete->buffer;

        int command_count = sizeof(command_table) / sizeof(command_entry_t);

        for (int i = 0; i < command_count; i++) {
            if (command_table[i].command == instruccion) {
                command_table[i].handler(&args_op);
                break;
            }
        }

        destroy_package(paquete);
    }

    return NULL;
}

void split_by_colon(const char* source, char** left, char** right) {
    const char* sep_pos = strchr(source, ':');

    if (!sep_pos) {
        // No se encontró ":" → devolvemos copias y right vacío
        *left = strdup(source);
        *right = strdup("");
        return;
    }

    size_t left_len = sep_pos - source;
    size_t right_len = strlen(sep_pos + 1);

    // Reservamos memoria para ambos strings (+1 para el '\0')
    *left  = malloc(left_len + 1);
    *right = malloc(right_len + 1);

    if (!*left || !*right) {
        fprintf(stderr, "Error al reservar memoria\n");
        exit(1);
    }

    // Copiamos las partes
    memcpy(*left, source, left_len);
    (*left)[left_len] = '\0';

    memcpy(*right, sep_pos + 1, right_len);
    (*right)[right_len] = '\0';
}


bool create_file_call(args_operation_t* args) {
    int qc_id = buffer_read_int32(args->buffer);
    char* file_tag = buffer_read_string(args->buffer);
    char* file;
    char* tag;
    
    split_by_colon(file_tag, &file, &tag);
    loggear_info(logger, "##QC %d - File Creado %s",qc_id, file_tag);

    free(file_tag);
    op_code response_type = OP_OK;
    bool result = create_file(filesystem, file, tag);

    t_buffer* buffer = buffer_create(0);
    if (!result){
        response_type = OP_ERROR;
        buffer_add_string(buffer, "Falló operación CREATE");
    }

    t_package *paquete = create_package(response_type, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    usleep(filesystem->retardo_operacion);
    return true;
}

bool truncate_file_call(args_operation_t* args) {
    int qc_id = buffer_read_int32(args->buffer);
    char* file_tag = buffer_read_string(args->buffer);
    char* file;
    char* tag;
    char* size = buffer_read_string(args->buffer);
    
    split_by_colon(file_tag, &file, &tag);

    loggear_info(logger, "##QC %d - File Truncado %s - Tamaño: %s",qc_id, file_tag, size);
    free(file_tag);

    op_code response_type = OP_OK;

    bool result = truncate_file(qc_id, filesystem, file, tag, atoi(size));

    t_buffer* buffer = buffer_create(0);
    if (!result){
        response_type = OP_ERROR;
        buffer_add_string(buffer, "Falló operación TRUNCATE");
    }

    t_package *paquete = create_package(response_type, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);
    usleep(filesystem->retardo_operacion);
    return true;
}

bool write_to_file_call(args_operation_t* args) {
    int qc_id = buffer_read_int32(args->buffer);
    char* file_tag = buffer_read_string(args->buffer);
    char* file;
    char* tag;
    int num_bloque = buffer_read_int32(args->buffer);
    
    char* data = malloc(filesystem->block_size + 1);
    buffer_read(args->buffer, data, filesystem->block_size);
    data[filesystem->block_size] = '\0';
    
    split_by_colon(file_tag, &file, &tag);
    loggear_info(logger,"##QC %d - Bloque Lógico escrito %s - Número de Bloque: %d", qc_id, file_tag, num_bloque);
    free(file_tag);

    op_code response_type = OP_OK;
    t_buffer* buffer = buffer_create(0);
    bool result = write_block(qc_id, filesystem, file, tag, num_bloque, data);

    if (!result){
        response_type = OP_ERROR;
        buffer_add_string(buffer, "Falló operación WRITE");
    }

    t_package *paquete = create_package(response_type, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    usleep(filesystem->retardo_operacion);
    return true;
}

bool read_from_file_call(args_operation_t* args) {
    int qc_id = buffer_read_int32(args->buffer);
    char* file_tag = buffer_read_string(args->buffer);
    char* file;
    char* tag;
    int num_bloque = buffer_read_int32(args->buffer);
    
    split_by_colon(file_tag, &file, &tag);

    loggear_info(logger,"##QC %d - Bloque Lógico Leído %s - Número de Bloque: %d", qc_id, file_tag, num_bloque);
    free(file_tag);

    char* lectura = read_block(qc_id, filesystem, file, tag, num_bloque);

    op_code response_type = OP_OK;
    t_buffer* buffer = buffer_create(0);
    
    if (lectura == NULL)
    {
        response_type = OP_ERROR;
        lectura = strdup("Error leyendo bloque");
    }
    
    buffer_add(buffer, lectura, filesystem->block_size);

    t_package *paquete = create_package(response_type, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);
    free(lectura);
    free(file);
    free(tag);
    usleep(filesystem->retardo_operacion);
    return true;
}

bool tag_file_call(args_operation_t* args) {
    int qc_id = buffer_read_int32(args->buffer);
    char* file_tag_base = buffer_read_string(args->buffer);
    char* file_base;
    char* tag_base;

    split_by_colon(file_tag_base, &file_base, &tag_base);

    char* file_tag_nuevo = buffer_read_string(args->buffer);
    char* file_nuevo;
    char* tag_nuevo;

    split_by_colon(file_tag_nuevo, &file_nuevo, &tag_nuevo);
    loggear_info(logger, "##QC %d - Tag creado: %s", qc_id, file_tag_nuevo);
    free(file_tag_base);
    free(file_tag_nuevo);

    op_code response_type = OP_OK;
    char* message = NULL;

    if(strcmp(file_base, file_nuevo) != 0){
        response_type = OP_ERROR;
        message = "El file del tag nuevo debe ser igual al del tag base.";
    }

    bool res = duplicate_tag(qc_id, filesystem, file_base, tag_base, tag_nuevo);
    
    if (!res){
        response_type = OP_ERROR;
        message = "Error al duplicar el tag.";
    }


    t_buffer* buffer = buffer_create(0);
    if (message != NULL)
    {
        buffer_add_string(buffer, message);
    }
    
    t_package *paquete = create_package(response_type, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    usleep(filesystem->retardo_operacion);
    return true;
}


bool commit_file_call(args_operation_t* args) {
    int qc_id = buffer_read_int32(args->buffer);
    char* file_tag = buffer_read_string(args->buffer);
    char* file;
    char* tag;

    split_by_colon(file_tag, &file, &tag);
    loggear_info(logger, "##QC %d - Commit de file %s", qc_id, file_tag);
    free(file_tag);

    op_code response_type = OP_OK;
    char* message = NULL;

    bool res = commit(qc_id, filesystem, file, tag);
    
    t_buffer* buffer = buffer_create(0);

    if (!res){
        response_type = OP_ERROR;
        message = "Falló operación COMMIT";
        buffer_add_string(buffer, message);
    }


    t_package *paquete = create_package(response_type, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);

    usleep(filesystem->retardo_operacion);
    return true;
}

bool delete_tag_call(args_operation_t* args) {
    int qc_id = buffer_read_int32(args->buffer);
    char* file_tag = buffer_read_string(args->buffer);
    char* file;
    char* tag;

    split_by_colon(file_tag, &file, &tag);

    loggear_info(logger, "##QC %d - Tag eliminado %s", qc_id, file_tag);
    free(file_tag);

    op_code response_type = OP_OK;

    bool result = delete_tag(qc_id, filesystem, file, tag);
    t_buffer* buffer = buffer_create(0);

    if (!result){
        response_type = OP_ERROR;
        buffer_add_string(buffer, "Falló operación DELETE");
    }

    t_package *paquete = create_package(response_type, buffer);
    send_package(args->worker_fd, paquete);
    destroy_package(paquete);
    
    usleep(filesystem->retardo_operacion);
    return true;
}