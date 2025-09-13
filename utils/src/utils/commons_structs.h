#ifndef UTILS_COMMONS_STRUCTS_H_
#define UTILS_COMMONS_STRUCTS_H_

#include <stdbool.h>
#include <stdint.h>
#include "utils/logger.h"
#include <commons/config.h>

// Estructuras compartidas entre módulos

// Identifica un Worker conectado al Master
typedef struct {
    int fd;
    char id[64];
    bool busy;
    int current_qid;
} worker_t;

// Representa un Query Control conectado y su solicitud
typedef struct {
    int32_t fd;
    uint32_t query_id;
    char* path;
    uint32_t prioridad;
} qc_t;

// Recursos comunes del proceso Worker
typedef struct {
    t_logger* logger;
    t_config* config;
} app_resources_base_t;

// Recursos comunes del proceso Worker
typedef struct {
    app_resources_base_t base;
    int master_fd;
    int storage_fd;
    const char* worker_id;
} worker_resources_t;

// Recursos comunes del proceso Query Control
typedef struct {
    app_resources_base_t base;
    int socket_master;
} qc_resources_t;

#endif // UTILS_COMMONS_STRUCTS_H_
