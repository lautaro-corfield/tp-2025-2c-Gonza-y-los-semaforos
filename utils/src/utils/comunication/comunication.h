#ifndef UTILS_COMUNICATION_H_
#define UTILS_COMUNICATION_H_

#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

typedef enum {
    MODULO_QC,
    MODULO_MASTER,
    MODULO_WORKER,
    MODULO_STORAGE
} t_modulo;

typedef enum {
    HANDSHAKE, //-> OBLIGATORIO PARA EMPEAR A RECIBIR OPERACIONES
    EJECUTAR_QUERY,
    LEER_QUERY,
    LECTURA_WORKER,
    FIN_EJECUCION,
    ASIGNAR_QUERY,
} op_code;


void autentificarse(int socket_fd, t_modulo modulo_origen);

t_modulo obtener_tipo_cliente_conectado(int socket_fd);

// Cliente/servidor
/**
 * @brief Crea un socket servidor TCP y comienza a escuchar.
 * @param ip IP local (NULL para cualquier interfaz, recomendado).
 * @param puerto Puerto en formato string (ej.: "9001").
 * @return File descriptor del socket de escucha o -1 si falla.
 *
 * Ejemplo:
 *   int server = iniciar_servidor(NULL, "9001");
 */
int iniciar_servidor(const char* ip, const char* puerto);

/**
 * @brief Bloquea esperando una conexión entrante y la acepta.
 * @param socket_servidor FD devuelto por iniciar_servidor.
 * @return FD del cliente aceptado o -1 si falla.
 *
 * Ejemplo:
 *   int cliente = esperar_cliente(server);
 */
int esperar_cliente(int socket_servidor);

/**
 * @brief Crea un socket cliente TCP y se conecta al servidor remoto.
 * @param ip IP del servidor (ej.: "127.0.0.1").
 * @param puerto Puerto del servidor (ej.: "9001").
 * @return FD del socket conectado o -1 si falla.
 *
 * Ejemplo:
 *   int fd = crear_conexion("127.0.0.1", "9001");
 */
int crear_conexion(const char* ip, const char* puerto);

/**
 * @brief Cierra un socket si es válido.
 * @param socket_fd File descriptor del socket.
 *
 * Ejemplo:
 *   liberar_conexion(fd);
 */
void liberar_conexion(int socket_fd);


#endif // UTILS_COMUNICATION_H_