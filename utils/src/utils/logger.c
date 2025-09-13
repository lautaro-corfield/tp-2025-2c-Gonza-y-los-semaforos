#include "logger.h"
#include <stdarg.h>

t_logger* logger_create(char* path, char* program_name, bool is_active_console, t_log_level level){ 
    
    t_logger* new_logger = malloc(sizeof(t_logger)); 
    
    // Inicializar logger de commons 
    new_logger->log = log_create(path, program_name, is_active_console, level);
    
    // Inicializar mutex 
    pthread_mutex_init(&new_logger->mutex, NULL); return new_logger; 
} 

void logger_destroy(t_logger* logger) { 
    if (logger == NULL) return; 
    log_destroy(logger->log); 
    pthread_mutex_destroy(&logger->mutex); free(logger); 
}


void loggear_info(t_logger* logger, const char* formato, ...) {
    va_list args;
    va_start(args, formato);

    pthread_mutex_lock(&logger->mutex);
    log_info(logger->log, formato, args);  // PASAR va_list
    pthread_mutex_unlock(&logger->mutex);

    va_end(args);
}

void loggear_warning(t_logger* logger, const char* formato, ...) {
    va_list args;
    va_start(args, formato);

    pthread_mutex_lock(&logger->mutex);
    log_warning(logger->log, formato, args);
    pthread_mutex_unlock(&logger->mutex);

    va_end(args);
}

void loggear_error(t_logger* logger, const char* formato, ...) {
    va_list args;
    va_start(args, formato);

    pthread_mutex_lock(&logger->mutex);
    log_error(logger->log, formato, args);
    pthread_mutex_unlock(&logger->mutex);

    va_end(args);
}
