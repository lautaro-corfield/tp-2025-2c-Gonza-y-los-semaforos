#ifndef WORKER_HANDLER_H
#define WORKER_HANDLER_H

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
#include <stdio.h>

typedef struct {
    int worker_fd;
    char* operandos;
    char* data_to_send;
} args_operation_t;
typedef struct {
    const char* command;
    bool (*handler)(args_operation_t* args);
} command_entry_t;

extern command_entry_t command_table[];

bool create_file_call(args_operation_t* args);
bool truncate_file_call(args_operation_t* args);
bool write_to_file_call(args_operation_t* args);
bool read_from_file_call(args_operation_t* args);
bool tag_file_call(args_operation_t* args);
bool flush_file_call(args_operation_t* args);
bool commit_file_call(args_operation_t* args);
bool delete_file_call(args_operation_t* args);
bool end_file_call(args_operation_t* args);


void * worker_handler(void* args);
void send_ok_to_worker(int worker_fd, op_code response_type, char* message);
void send_error_to_worker(int worker_fd);
#endif // WORKER_HANDLER_H