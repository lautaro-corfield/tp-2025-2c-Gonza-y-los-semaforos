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

bool create_file(const char* operands, int worker_fd);
bool truncate_file(const char* operands, int worker_fd);
bool write_to_file(const char* operands, int worker_fd);
bool read_from_file(const char* operands, int worker_fd);
bool tag_file(const char* operands, int worker_fd);
bool flush_file(const char* operands, int worker_fd);
bool commit_file(const char* operands, int worker_fd);
bool end_file(const char* operands, int worker_fd);


typedef struct {
    const char* command;
    bool (*handler)(const char*, int);
} command_entry_t;

extern command_entry_t command_table[];

void* worker_handler(void* args);
void* send_ok_to_work(int worker_fd);
void* send_error_to_work(int worker_fd);
#endif // WORKER_HANDLER_H