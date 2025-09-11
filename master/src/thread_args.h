#ifndef THREAD_ARGS_H_
#define THREAD_ARGS_H_

#include "master.h"

/* Datos que se pasan al hilo que atiende cada nueva conexión. */
typedef struct {
    master_t* master;  /* Puntero al estado global del Master (compartido). */
    int* client_fd;     /* Descriptor de socket del cliente aceptado. */
} thread_args_t;

#endif // THREAD_ARGS_H_
