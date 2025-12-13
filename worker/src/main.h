#ifndef WORKER_H
#define WORKER_H

#include <utils/commons_structs.h>
#include <utils/logger.h>
#include <commons/config.h>
#include <commons/string.h>
#include <memory.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h> // Para FILE*
#include <time.h>

// --- Structs y Prototipos ---

typedef struct {
    int fd;
    bool* interruption_flag;
    char** motivo;
    bool* ejecutar;
} interruption_args_t;

typedef struct{
    char* path;
    int pc;
    t_list* instrucciones;
    int32_t id;
} qc_t;

bool inicializar(worker_resources_t* res, int argc, char* argv[]);

qc_t* recibir_query(int socket_cliente, app_resources_base_t res);
qc_t * inicializar_qc(t_buffer* data, app_resources_base_t res);
t_list* leer_instrucciones_de_archivo(char* path, app_resources_base_t res);
t_instruccion* obtener_siguiente_instruccion(qc_t* qc,t_logger *logger);

bool realizar_handshake_worker(int socket, int32_t worker_id, t_logger* logger);
bool realizar_handshake_storage(worker_resources_t * res);
bool realizar_handshake_interrupt(int socket, int32_t worker_id, t_logger* logger);
void liberar_recursos(worker_resources_t* res);

void set_interruption(void* args);
void send_to_storage(int storage_fd, t_buffer* buffer);
void interrumpir_ejecucion(qc_t* qc, int socket_cliente, t_logger* logger, char* motivo_interrupcion);
void finalizar_ejecucion(qc_t* qc, worker_resources_t* res, char* motivo);
void qc_destroy(qc_t * qc);
void instruccion_destroy(t_instruccion* inst);
void send_to_master(worker_resources_t* res, char* file_tag, char* lectura);


bool ejecutar_flush(worker_resources_t* res, t_instruccion* instruccion);
bool flushear_todo(worker_resources_t* res);
bool ejecutar_instruccion(worker_resources_t* res, t_instruccion* instruccion, int conexion_principal, qc_t * qc);
bool escuchar_storage(worker_resources_t * res, char * informacion);
bool conectar_a_master(worker_resources_t* res);
bool conectar_interrupter_master(worker_resources_t* res);
bool conectar_a_storage(worker_resources_t* res);
bool conectar_a_servidores(worker_resources_t* res);

bool enviar_instruccion_storage(worker_resources_t* res, t_instruccion * instruccion);

#endif