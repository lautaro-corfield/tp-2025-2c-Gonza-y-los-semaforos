#ifndef THREAD_ARGS_H_
#define THREAD_ARGS_H_

#include "comunication/comunication.h"

/* Datos que se pasan al hilo que atiende cada nueva conexión. */
typedef struct {
    //master_t* master;  /* Puntero al estado global del Master (compartido). */
    int* client_fd;     /* Descriptor de socket del cliente aceptado. */
    t_nuevo_cliente* cliente;   /* Payload recibido en el handshake (NULL si no hay). */
} thread_args_t;

thread_args_t* create_thread_args(int* client_fd, t_nuevo_cliente* cliente);

void destroy_thread_args(thread_args_t* args);


#endif // THREAD_ARGS_H_
