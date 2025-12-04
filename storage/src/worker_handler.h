#ifndef WORKER_HANDLER_H
#define WORKER_HANDLER_H

#include <utils/logger.h>
#include <commons/config.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/commons_structs.h>
#include <fs.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>

typedef struct {
    int worker_fd;
    t_buffer* buffer;
    int retardo_acceso_bloque;
} args_operation_t;

typedef struct {
    const op_code command;
    bool (*handler)(args_operation_t* args);
} command_entry_t;


extern int cantidad_workers;
extern pthread_mutex_t mutex_workers;
extern command_entry_t command_table[];
extern fs_t* filesystem;

bool create_file_call(args_operation_t* args);
bool truncate_file_call(args_operation_t* args);
bool write_to_file_call(args_operation_t* args);
bool read_from_file_call(args_operation_t* args);
bool tag_file_call(args_operation_t* args);
bool flush_file_call(args_operation_t* args);
bool commit_file_call(args_operation_t* args);
bool delete_tag_call(args_operation_t* args);

void * worker_handler(void* args);
void send_ok_to_worker(int worker_fd, op_code response_type, char* message);
void send_error_to_worker(int worker_fd);
#endif // WORKER_HANDLER_H