#include "logger.h"

t_log* iniciar_logger(char* file, char *process_name, bool is_active_console, t_log_level level)
{
	t_log* nuevo_logger;
	nuevo_logger = log_create(file, process_name, true, level);
	return nuevo_logger;
}