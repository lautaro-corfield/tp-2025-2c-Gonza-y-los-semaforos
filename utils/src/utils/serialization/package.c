#include "package.h"
#include <errno.h>


t_package* create_package(op_code opcode, t_buffer* buffer) 
{
    t_package* package = malloc(sizeof(t_package));
    package->opcode = opcode;
    package->buffer = buffer;
    return package;
}

void destroy_package(t_package* package) 
{
    if (package) {
        buffer_destroy(package->buffer);
        free(package);
        package = NULL;
    } 
}

int send_package(int socket, t_package* package) 
{
    int32_t bytes;
    void* serialized_data = serialize_package(package, &bytes);
    int sent = send(socket, serialized_data, bytes, 0);
    free(serialized_data);
    return sent;
}


void* serialize_package(t_package* package, int32_t* total_size) 
{
    if (package->buffer != NULL){
        *total_size = sizeof(op_code) + sizeof(int32_t) + package->buffer->stream_size;
    } else {
        *total_size = sizeof(op_code) + sizeof(int32_t);
    }
    

    void* stream = malloc(*total_size); 

    int32_t offset = 0;

    memcpy(stream + offset, &(package->opcode), sizeof(op_code));
    offset += sizeof(op_code);

    if (package->buffer != NULL) {
        
        memcpy(stream + offset, &(package->buffer->stream_size), sizeof(int32_t));
        offset += sizeof(int32_t);

        memcpy(stream + offset, package->buffer->stream, package->buffer->stream_size);

    } else {
        int32_t zero_size = 0;
        memcpy(stream + offset, &zero_size, sizeof(int32_t));
    }

    return stream;
}

t_package* recv_package(int socket) 
{
    op_code opcode;
    int32_t buffer_stream_size;
    
    if (recv(socket, &opcode, sizeof(op_code), MSG_WAITALL) <= 0) {
        return NULL; 
    }

    if (recv(socket, &buffer_stream_size, sizeof(int32_t), MSG_WAITALL) <= 0) {
        return NULL; 
    }

    t_buffer* buffer = buffer_create(buffer_stream_size);

    if (buffer_stream_size > 0) {
        if (recv(socket, buffer->stream, buffer_stream_size, MSG_WAITALL) <= 0) {
            buffer_destroy(buffer);
            return NULL;
        }
    }

    t_package* package = create_package(opcode, buffer);

    return package;
}

// Función para recibir paquetes en sockets no bloqueantes
t_package* recv_package_nonblocking(int socket)
{
    op_code opcode;
    int32_t buffer_stream_size;

    // Intentar recibir sin MSG_WAITALL para sockets no bloqueantes
    ssize_t bytes_received = recv(socket, &opcode, sizeof(op_code), 0);
    if (bytes_received == 0) {
        // Conexión cerrada por el peer
        return NULL;
    } else if (bytes_received < 0) {
        // Error - verificar si es EAGAIN/EWOULDBLOCK (no hay datos)
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return NULL; // No hay datos disponibles
        } else {
            return NULL; // Error real
        }
    } else if (bytes_received != sizeof(op_code)) {
        // Recibidos datos parciales, problema
        return NULL;
    }

    bytes_received = recv(socket, &buffer_stream_size, sizeof(int32_t), 0);
    if (bytes_received != sizeof(int32_t)) {
        return NULL;
    }

    t_buffer* buffer = buffer_create(buffer_stream_size);

    if (buffer_stream_size > 0) {
        bytes_received = recv(socket, buffer->stream, buffer_stream_size, 0);
        if (bytes_received != buffer_stream_size) {
            buffer_destroy(buffer);
            return NULL;
        }
    }

    t_package* package = create_package(opcode, buffer);

    return package;
}