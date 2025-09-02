// Implementación de utilidades de comunicación basadas en la guía UTN SO sockets
#include <utils/comunication/comunication.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>

// ------------------------ Helpers internos ------------------------

static int _enviar_todo(int fd, const void* data, int bytes) {
    int total = 0;
    const char* p = (const char*)data;
    while (total < bytes) {
        int enviados = send(fd, p + total, (size_t)(bytes - total), 0);
        if (enviados <= 0) return enviados; // error o desconexión
        total += enviados;
    }
    return total;
}

static int _recibir_todo(int fd, void* data, int bytes) {
    int total = 0;
    char* p = (char*)data;
    while (total < bytes) {
        int recibidos = recv(fd, p + total, (size_t)(bytes - total), 0);
        if (recibidos <= 0) return recibidos; // error o desconexión
        total += recibidos;
    }
    return total;
}

static void* _serializar_paquete(const t_paquete* paquete, int* bytes_out) {
    // Layout: [op_code][buffer.size][buffer.stream]
    int bytes = (int)sizeof(int) + (int)sizeof(int) + paquete->buffer->size;
    void* magic = malloc((size_t)bytes);
    int offset = 0;

    memcpy((char*)magic + offset, &paquete->codigo_operacion, sizeof(int));
    offset += (int)sizeof(int);

    memcpy((char*)magic + offset, &paquete->buffer->size, sizeof(int));
    offset += (int)sizeof(int);

    memcpy((char*)magic + offset, paquete->buffer->stream, (size_t)paquete->buffer->size);
    offset += paquete->buffer->size;

    if (bytes_out) *bytes_out = bytes;
    return magic;
}

// ------------------------ Cliente / Servidor ------------------------

int iniciar_servidor(const char* ip, const char* puerto) {
    struct addrinfo hints, *servinfo, *p;
    int yes = 1;
    int socket_servidor = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;      // IPv4 o IPv6
    hints.ai_socktype = SOCK_STREAM;  // TCP
    hints.ai_flags = AI_PASSIVE;      // para bind

    int rv = getaddrinfo(ip, puerto, &hints, &servinfo);
    if (rv != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(rv));
        return -1;
    }

    for (p = servinfo; p != NULL; p = p->ai_next) {
        socket_servidor = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (socket_servidor == -1) continue;

        setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int));

        if (bind(socket_servidor, p->ai_addr, p->ai_addrlen) == -1) {
            close(socket_servidor);
            socket_servidor = -1;
            continue;
        }
        break;
    }

    freeaddrinfo(servinfo);

    if (socket_servidor == -1) return -1;
    if (listen(socket_servidor, SOMAXCONN) == -1) {
        close(socket_servidor);
        return -1;
    }

    return socket_servidor;
}

int esperar_cliente(int socket_servidor) {
    struct sockaddr_storage their_addr;
    socklen_t addr_size = sizeof(their_addr);
    int socket_cliente = accept(socket_servidor, (struct sockaddr*)&their_addr, &addr_size);
    return socket_cliente; // -1 en error
}

int crear_conexion(const char* ip, const char* puerto) {
    struct addrinfo hints, *servinfo, *p;
    int socket_cliente = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    int rv = getaddrinfo(ip, puerto, &hints, &servinfo);
    if (rv != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(rv));
        return -1;
    }

    for (p = servinfo; p != NULL; p = p->ai_next) {
        socket_cliente = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (socket_cliente == -1) continue;
        if (connect(socket_cliente, p->ai_addr, p->ai_addrlen) == -1) {
            close(socket_cliente);
            socket_cliente = -1;
            continue;
        }
        break;
    }

    freeaddrinfo(servinfo);
    return socket_cliente; // -1 en error
}

void liberar_conexion(int socket_fd) {
    if (socket_fd >= 0) close(socket_fd);
}

// ------------------------ Envíos simples ------------------------

void enviar_mensaje(const char* mensaje, int socket_fd) {
    t_paquete* paquete = crear_paquete(OP_MENSAJE);
    int len = (int)strlen(mensaje) + 1; // incluye terminador
    agregar_a_paquete(paquete, mensaje, len);
    enviar_paquete(paquete, socket_fd);
    eliminar_paquete(paquete);
}

char* recibir_mensaje(int socket_fd) {
    int cod_op = recibir_operacion(socket_fd);
    if (cod_op != OP_MENSAJE) return NULL;

    int size_stream = 0;
    void* stream = recibir_buffer(&size_stream, socket_fd);
    if (!stream) return NULL;

    // stream = [tamanio(int)][mensaje]
    if (size_stream < (int)sizeof(int)) {
        free(stream);
        return NULL;
    }

    int len = 0;
    memcpy(&len, stream, sizeof(int));
    if (len < 0 || (int)sizeof(int) + len > size_stream) {
        free(stream);
        return NULL;
    }

    char* str = malloc((size_t)len + 1);
    memcpy(str, (char*)stream + sizeof(int), (size_t)len);
    str[len] = '\0';
    free(stream);
    return str;
}

// ------------------------ Paquetes genéricos ------------------------

t_paquete* crear_paquete(op_code codigo) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo;
    paquete->buffer = malloc(sizeof(t_buffer));
    paquete->buffer->size = 0;
    paquete->buffer->stream = NULL;
    return paquete;
}

/*

*/
void agregar_a_paquete(t_paquete* paquete, const void* valor, int tamanio) {
    if (tamanio <= 0) return;

    // Nuevo stream = [stream actual][tamanio(int)][valor]
    int nuevo_size = paquete->buffer->size + (int)sizeof(int) + tamanio;
    void* nuevo_stream = malloc((size_t)nuevo_size);

    int offset = 0;
    if (paquete->buffer->stream && paquete->buffer->size > 0) {
        memcpy((char*)nuevo_stream + offset, paquete->buffer->stream, (size_t)paquete->buffer->size);
        offset += paquete->buffer->size;
    }

    memcpy((char*)nuevo_stream + offset, &tamanio, sizeof(int));
    offset += (int)sizeof(int);
    memcpy((char*)nuevo_stream + offset, valor, (size_t)tamanio);
    offset += tamanio;

    free(paquete->buffer->stream);
    paquete->buffer->stream = nuevo_stream;
    paquete->buffer->size = nuevo_size;
}

void enviar_paquete(t_paquete* paquete, int socket_fd) {
    int bytes = 0;
    void* a_enviar = _serializar_paquete(paquete, &bytes);
    _enviar_todo(socket_fd, a_enviar, bytes);
    free(a_enviar);
}

void eliminar_paquete(t_paquete* paquete) {
    if (!paquete) return;
    if (paquete->buffer) {
        free(paquete->buffer->stream);
        free(paquete->buffer);
    }
    free(paquete);
}

// ------------------------ Recepciones genéricas ------------------------

int recibir_operacion(int socket_fd) {
    int cod_op;
    int res = _recibir_todo(socket_fd, &cod_op, (int)sizeof(int));
    if (res <= 0) return -1; // error o desconexión
    return cod_op;
}

void* recibir_buffer(int* size, int socket_fd) {
    int tam = 0;
    if (_recibir_todo(socket_fd, &tam, (int)sizeof(int)) <= 0) return NULL;
    if (tam < 0) return NULL;
    void* buffer = NULL;
    if (tam > 0) {
        buffer = malloc((size_t)tam);
        if (_recibir_todo(socket_fd, buffer, tam) <= 0) {
            free(buffer);
            return NULL;
        }
    }
    if (size) *size = tam;
    return buffer;
}

t_list* recibir_paquete(int socket_fd) {
    int cod_op = recibir_operacion(socket_fd);
    if (cod_op != OP_PAQUETE) return NULL;

    int size_stream = 0;
    void* stream = recibir_buffer(&size_stream, socket_fd);
    if (!stream) return NULL;

    t_list* valores = list_create();
    int offset = 0;
    while (offset < size_stream) {
        int tamanio = 0;
        memcpy(&tamanio, (char*)stream + offset, sizeof(int));
        offset += (int)sizeof(int);

        void* valor = malloc((size_t)tamanio);
        memcpy(valor, (char*)stream + offset, (size_t)tamanio);
        offset += tamanio;

        list_add(valores, valor);
    }

    free(stream);
    return valores;
}
