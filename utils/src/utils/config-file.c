#include <utils/config-file.h>

t_config* iniciar_config(char* path)
{
	t_config* nuevo_config = config_create(path);

	return nuevo_config;
}

char* obtener_valor_string_config(t_config* config, char* key)
{
	if (config_has_property(config, key)) return config_get_string_value(config, key);
	return NULL;
}
