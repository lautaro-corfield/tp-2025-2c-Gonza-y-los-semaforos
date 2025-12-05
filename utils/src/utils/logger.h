#ifndef LOGGER_H
#define LOGGER_H

#include <stdio.h>
#include <stdlib.h>
#include <commons/log.h>
#include <pthread.h>

typedef struct {
    t_log* log;
    pthread_mutex_t mutex; // Mutex para proteger el acceso al logger
}t_logger;

t_logger* logger_create( char* path, char* program_name, bool is_active_console, t_log_level level);

void logger_destroy(t_logger* logger);

void loggear_info(t_logger* logger, const char* formato, ...);

void loggear_warning(t_logger* logger, const char* formato, ...);

void loggear_error(t_logger* logger, const char* formato, ...);

#endif // LOGGER_H