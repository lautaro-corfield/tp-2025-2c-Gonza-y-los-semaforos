#include "logger.h"
#include <stdarg.h>
typedef enum {
    LOG_NIVEL_INFO,
    LOG_NIVEL_ERROR,
    LOG_NIVEL_WARNING,
    LOG_NIVEL_DEBUG
} log_nivel_t;

#define MAX_LOG_MSG 1024

t_logger* logger_create(char* path, char* program_name, bool is_active_console, t_log_level level){ 
    
    // Limpiar el archivo de log antes de crearlo.
    // fopen con modo "w" trunca el archivo si existe, o lo crea si no.
    FILE* f = fopen(path, "w");
    if (f != NULL) {
        fclose(f);
    }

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

void loggear_formateado(t_logger* logger, log_nivel_t nivel, const char* formato, va_list args) {
    char mensaje_formateado[MAX_LOG_MSG];
    vsnprintf(mensaje_formateado, sizeof(mensaje_formateado), formato, args);

    pthread_mutex_lock(&logger->mutex);
    switch (nivel) {
        case LOG_NIVEL_INFO:
            log_info(logger->log, "%s", mensaje_formateado);
            break;
        case LOG_NIVEL_ERROR:
            log_error(logger->log, "%s", mensaje_formateado);
            break;
        case LOG_NIVEL_WARNING:
            log_warning(logger->log, "%s", mensaje_formateado);
            break;
        case LOG_NIVEL_DEBUG:
            log_debug(logger->log, "%s", mensaje_formateado);
            break;
    }
    pthread_mutex_unlock(&logger->mutex);
}

void loggear_info(t_logger* logger, const char* formato, ...) {
    va_list args;
    va_start(args, formato);
    loggear_formateado(logger, LOG_NIVEL_INFO, formato, args);
    va_end(args);
}

void loggear_error(t_logger* logger, const char* formato, ...) {
    va_list args;
    va_start(args, formato);
    loggear_formateado(logger, LOG_NIVEL_ERROR, formato, args);
    va_end(args);
}

void loggear_warning(t_logger* logger, const char* formato, ...) {
    va_list args;
    va_start(args, formato);
    loggear_formateado(logger, LOG_NIVEL_WARNING, formato, args);
    va_end(args);
}

void loggear_debug(t_logger* logger, const char* formato, ...) {
    va_list args;
    va_start(args, formato);
    loggear_formateado(logger, LOG_NIVEL_DEBUG, formato, args);
    va_end(args);
}
