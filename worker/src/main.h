#ifndef WORKER_H
#define WORKER_H

#include <utils/commons_structs.h>
#include <utils/logger.h>
#include <commons/config.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/commons_structs.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h> // Para FILE*

// --- Structs y Prototipos ---

typedef struct {
    int fd;
    bool* interruption_flag;
    char* motivo;
} interruption_args_t;

typedef struct{
    char* path;
    int pc;
    t_list* instrucciones;
    int32_t id;
} qc_t;

typedef struct {
    char* file_tag;
    int numero_pagina;
    bool cargada;
} t_pagina;

typedef struct {
    int tamanio_total;
    int tamanio_pagina;
    int cantidad_paginas;
    void* bloque_memoria;
    t_list* tabla_paginas;
} t_memoria;

bool inicializar(worker_resources_t* res, int argc, char* argv[]);

qc_t* recibir_query(int socket_cliente, t_logger * logger);
qc_t * inicializar_qc(t_buffer* data, t_logger *logger);
t_list* leer_instrucciones_de_archivo(char* path, t_logger * logger);
t_instruccion* obtener_siguiente_instruccion(qc_t* qc,t_logger *logger);

void realizar_handshake_worker(int socket, int32_t worker_id, t_logger* logger);
void liberar_recursos(worker_resources_t* res);
void realizar_handshake_storage(worker_resources_t * res);
void realizar_handshake_interrupt(int socket, int32_t worker_id, t_logger* logger);

void set_interruption(void* args);
void send_to_storage(worker_resources_t* res, t_instruccion* instruccion);
void interrumpir_ejecucion(qc_t* qc, int socket_cliente, t_logger* logger, const char* motivo_interrupcion);
void finalizar_ejecucion(qc_t* qc, int socket_cliente, t_logger* logger);
void qc_destroy(qc_t * qc);


void destruir_memoria();
void instruccion_destroy(t_instruccion* inst);

bool inicializar_memoria(worker_resources_t *res, int tamanio_total);
bool ejecutar_instruccion(worker_resources_t* res, t_instruccion* instruccion, int conexion_principal, qc_t * qc);
bool escuchar_storage(worker_resources_t * res, char * informacion);
bool conectar_a_master(worker_resources_t* res);
bool conectar_interrupter_master(worker_resources_t* res);
bool conectar_a_storage(worker_resources_t* res);
bool conectar_a_servidores(worker_resources_t* res);

#endif