#include "logger.h"

t_logger* iniciar_logger(char* file, char *process_name, bool is_active_console, t_log_level level){

	t_logger* nuevo_logger;
	nuevo_logger = log_create(file, process_name, true, level);
	return nuevo_logger;
}


void * loggear_info(t_logger* logger, char * mensaje){

    pthread_mutex_lock(&logger->mutex);    
	log_info(logger->log, mensaje);
	pthread_mutex_unlock(&logger->mutex);

}
