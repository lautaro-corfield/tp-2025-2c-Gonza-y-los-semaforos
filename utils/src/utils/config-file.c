#include <utils/config-file.h>

t_config* iniciar_config(const char* path)
{
	// commons/config.h usa char* en su API; hacemos cast controlado.
	t_config* nuevo_config = config_create((char*)path);

	return nuevo_config;
}

char* obtener_valor_string_config(t_config* config, const char* key)
{
	if (config_has_property(config, (char*)key)) return config_get_string_value(config, (char*)key);
	return NULL;
}
