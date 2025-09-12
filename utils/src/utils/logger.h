#include <stdio.h>
#include <stdlib.h>
#include <commons/log.h>

typedef struct {
    t_log* log;
    pthread_mutex_t mutex; // Mutex para proteger el acceso al logger
}t_logger;

t_logger* iniciar_logger(char* file, char *process_name, bool is_active_console, t_log_level level);

void * loggear(t_log* log,  ,char * mensaje);
