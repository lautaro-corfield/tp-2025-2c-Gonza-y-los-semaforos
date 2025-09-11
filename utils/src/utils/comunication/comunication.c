// Implementación de utilidades de comunicación basadas en la guía UTN SO sockets
#include <utils/comunication/comunication.h>


// ------------------------ HANDSHAKE ------------------------

void autentificarse(int socket_fd, t_modulo modulo_origen)
{
    t_buffer* buffer = buffer_create(sizeof(t_modulo));
    buffer_add(buffer, &modulo_origen, sizeof(t_modulo));

    t_package* paquete = create_package(HANDSHAKE, buffer);
    
    send_package(socket_fd, paquete);

    destroy_package(paquete);

}

// Devuelve el tipo de modulo que se conecto o -1 en caso de error
t_modulo obtener_tipo_cliente_conectado(int socket_fd){

    t_modulo modulo_origen;

    t_package* paquete = recv_package(socket_fd);

    if(paquete == NULL || paquete->opcode != HANDSHAKE){
        //Si no se recibe un paquete o no es un handshake, devolvemos error
        if(paquete) destroy_package(paquete);
        return -1;
    }

    buffer_read(paquete->buffer->stream, &modulo_origen, sizeof(t_modulo));

    destroy_package(paquete);

    return modulo_origen;

}

// ------------------------ Cliente / Servidor ------------------------

// TODO: Eliminar impresiones por consola. Funciones genericas no deben imprimir.
// Los prints seran hechos por el modulo que use estas funciones mediante logs.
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

