#ifndef STORAGE_H
#define STORAGE_H

#include <utils/logger.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#include <utils/logger.h>
#include <utils/thread_args.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/logger.h>
#include <utils/protocol.h>

#include <utils/commons_structs.h>
#include <utils/comunication/comunication.h>

#include <commons/config.h>

#include "worker_handler.h"
#include "fs.h"

typedef struct {
    pthread_mutex_t mutex_archivos;
    t_logger * logger;
    t_config * config;
    int server_fd;
} storage_resources_t;

typedef struct {
    int worker_fd;
    t_nuevo_cliente* cliente;
    t_logger * logger;
    t_config * config;
} worker_args_t;

bool inicializar(storage_resources_t* res, int argc, char* argv[]);

void liberar_recursos(storage_resources_t* res);
void confirm_handshake_worker(int worker_fd);

#endif
