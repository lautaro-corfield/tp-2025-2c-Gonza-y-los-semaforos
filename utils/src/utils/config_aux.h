#ifndef CONFIG_AUX_H_
#define CONFIG_AUX_H_

#include <commons/config.h>
#include <stdbool.h>

/**
 * Agrega un valor al array representado por la key indicada dentro del config.
 * Devuelve true si el valor fue agregado (es decir, no existía previamente).
 */
bool config_aux_add_value(t_config* config, char* key, char* value);

/**
 * Quita un valor del array representado por la key indicada dentro del config.
 * Devuelve true si el valor existía y fue eliminado.
 */
bool config_aux_remove_value(t_config* config, char* key, char* value);

#endif /* CONFIG_AUX_H_ */
