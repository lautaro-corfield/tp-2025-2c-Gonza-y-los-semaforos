#include <stdlib.h>
#include <stdio.h>
#include <commons/config.h>

t_config* iniciar_config(const char* path);

char* obtener_valor_string_config(t_config* config, const char* key);
