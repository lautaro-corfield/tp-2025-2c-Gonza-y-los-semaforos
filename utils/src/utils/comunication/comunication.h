#ifndef UTILS_COMUNICATION_H_
#define UTILS_COMUNICATION_H_

#include <commons/collections/list.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdint.h>

/**
 * @title Utilidades de Comunicación TCP
 * @brief API simple para crear servidores/clients y enviar/recibir mensajes o paquetes serializados.
 *
 * Ejemplo (Servidor - Master):
 *
 *   int server = iniciar_servidor(NULL, "9001");
 *   int cliente = esperar_cliente(server);
 *   char* hs = recibir_mensaje(cliente); // "HANDSHAKE_QC"
 *   enviar_mensaje("HANDSHAKE_OK", cliente);
 *   free(hs);
 *   liberar_conexion(cliente);
 *   liberar_conexion(server);
 *
 * Ejemplo (Cliente - Query Control):
 *
 *   int fd = crear_conexion("127.0.0.1", "9001");
 *   enviar_mensaje("HANDSHAKE_QC", fd);
 *   char* resp = recibir_mensaje(fd); // "HANDSHAKE_OK"
 *   free(resp);
 *   liberar_conexion(fd);
 */

// Códigos de operación base para el protocolo
/**
 * @enum op_code
 * @brief Códigos de operación para identificar el tipo de contenido.
 * @var OP_MENSAJE Mensaje simple (string) empaquetado como TLV interno.
 * @var OP_PAQUETE Paquete genérico con 0..N elementos (TLVs) en su stream.
 */
typedef enum {
    OP_MENSAJE = 0,
    OP_PAQUETE = 1
} op_code;

/**
 * @struct t_buffer
 * @brief Buffer serializado que viaja dentro de un paquete.
 * @var t_buffer::size Tamaño en bytes del stream.
 * @var t_buffer::offset Desplazamiento actual dentro del payload.
 * @var t_buffer::stream Puntero a los bytes serializados (heap-allocated).
 */
typedef struct {
    uint32_t size;
    uint32_t offset;
    void* stream;
} t_buffer;

/**
 * @struct t_paquete
 * @brief Contenedor a enviar/recibir por socket: [op_code][buffer.size][buffer.stream]
 * @var t_paquete::codigo_operacion Código de operación del paquete.
 * @var t_paquete::buffer Datos serializados (t_buffer).
 */
typedef struct {
    uint8_t codigo_operacion;
    t_buffer* buffer;
} t_paquete;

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

// Envíos simples
/**
 * @brief Envía un mensaje simple como paquete OP_MENSAJE.
 * @param mensaje Cadena a enviar (se envía su longitud y contenido).
 * @param socket_fd Socket conectado.
 *
 * Ejemplo:
 *   enviar_mensaje("HANDSHAKE_QC", fd);
 */
void enviar_mensaje(const char* mensaje, int socket_fd);

/**
 * @brief Recibe un OP_MENSAJE y devuelve el string.
 * @param socket_fd Socket conectado.
 * @return String heap-allocated con terminador o NULL en error/op distinto.
 *
 * Ejemplo:
 *   char* resp = recibir_mensaje(fd); // "HANDSHAKE_OK"
 *   free(resp);
 */
char* recibir_mensaje(int socket_fd);

// Paquetes genéricos
/**
 * @brief Crea un paquete vacío con el código de operación indicado.
 * @param codigo Código de operación (OP_MENSAJE/OP_PAQUETE/etc.).
 * @return Puntero al paquete (heap-allocated).
 *
 * Ejemplo:
 *   t_paquete* p = crear_paquete(OP_PAQUETE);
 */
t_paquete* crear_paquete(op_code codigo);
/**
 * @brief Agrega un valor al stream del paquete bajo formato TLV.
 * @param paquete Paquete destino.
 * @param valor Puntero a los bytes a copiar.
 * @param tamanio Cantidad de bytes a agregar.
 *
 * El stream queda: [ ... stream previo ... ][tamanio(int)][valor]
 *
 * Ejemplo (enviar dos enteros):
 *   int a=10, b=20; t_paquete* p=crear_paquete(OP_PAQUETE);
 *   agregar_a_paquete(p, &a, sizeof(int));
 *   agregar_a_paquete(p, &b, sizeof(int));
 */
void agregar_a_paquete(t_paquete* paquete, const void* valor, int tamanio);
/**
 * @brief Serializa y envía un paquete por el socket.
 * @param paquete Paquete a enviar.
 * @param socket_fd Socket conectado.
 *
 * Formato en línea: [op_code][buffer.size][buffer.stream]
 */
void enviar_paquete(t_paquete* paquete, int socket_fd);
/**
 * @brief Libera memoria asociada al paquete (buffer incluido).
 * @param paquete Paquete a liberar.
 */
void eliminar_paquete(t_paquete* paquete);

// Recepciones genéricas
/**
 * @brief Lee el código de operación del siguiente paquete en el socket.
 * @param socket_fd Socket conectado.
 * @return op_code leído o -1 si hay error/desconexión.
 */
int recibir_operacion(int socket_fd);

/**
 * @brief Lee un buffer precedido por su tamaño.
 * @param size Salida: tamaño leído.
 * @param socket_fd Socket conectado.
 * @return Puntero a bytes (heap-allocated) o NULL si falla.
 */
void* recibir_buffer(int* size, int socket_fd);

/**
 * @brief Recibe un OP_PAQUETE y devuelve sus elementos como lista de void*.
 * @param socket_fd Socket conectado.
 * @return t_list* con 0..N elementos (cada item es un bloque malloc() con los bytes)
 *         o NULL si la operación no es OP_PAQUETE o hay error.
 *
 * Nota: el tamaño de cada item viene en el stream; debe conocerse el layout
 *       para deserializar correctamente (ej.: memcpy hacia tus structs).
 */
t_list* recibir_paquete(int socket_fd);

// Buffer utilities - según guía UTN
/**
 * @brief Crea un buffer con el tamaño especificado.
 * @param size Tamaño del buffer a crear.
 * @return Puntero al buffer creado o NULL si falla.
 */
t_buffer* buffer_create(uint32_t size);

/**
 * @brief Libera la memoria asociada al buffer.
 * @param buffer Buffer a liberar.
 */
void buffer_destroy(t_buffer* buffer);

/**
 * @brief Agrega datos al buffer en la posición actual del offset.
 * @param buffer Buffer destino.
 * @param data Datos a agregar.
 * @param size Cantidad de bytes a agregar.
 */
void buffer_add(t_buffer* buffer, const void* data, uint32_t size);

/**
 * @brief Lee datos del buffer desde la posición actual del offset.
 * @param buffer Buffer fuente.
 * @param data Buffer destino donde copiar los datos.
 * @param size Cantidad de bytes a leer.
 */
void buffer_read(t_buffer* buffer, void* data, uint32_t size);

/**
 * @brief Agrega un uint32_t al buffer.
 * @param buffer Buffer destino.
 * @param value Valor a agregar.
 */
void buffer_add_uint32(t_buffer* buffer, uint32_t value);

/**
 * @brief Lee un uint32_t del buffer.
 * @param buffer Buffer fuente.
 * @return Valor leído.
 */
uint32_t buffer_read_uint32(t_buffer* buffer);

/**
 * @brief Agrega un string al buffer con su longitud.
 * @param buffer Buffer destino.
 * @param string String a agregar.
 */
void buffer_add_string(t_buffer* buffer, const char* string);

/**
 * @brief Lee un string del buffer.
 * @param buffer Buffer fuente.
 * @return String leído (heap-allocated, debe ser liberado).
 */
char* buffer_read_string(t_buffer* buffer);

#endif // UTILS_COMUNICATION_H_