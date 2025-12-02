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
 * Agrega un valor al final del array representado por la key indicada dentro del config,
 * sin verificar si ya existe.
 */
bool config_aux_push_value(t_config* config, char* key, char* value);

/**
 * Quita un valor del array representado por la key indicada dentro del config.
 * Devuelve true si el valor existía y fue eliminado.
 */
bool config_aux_remove_value(t_config* config, char* key, char* value);

/**
 * Lee el valor en la posición indicada del array representado por la key.
 * Devuelve el valor como un string que debe ser liberado, o NULL si la posición es inválida.
 */
char* config_aux_get_value_at(t_config* config, char* key, int position);

/**
 * Elimina un valor en la posición indicada del array representado por la key.
 * Devuelve true si el valor fue eliminado exitosamente.
 */
bool config_aux_remove_value_at(t_config* config, char* key, int position);

/**
 * Sustituye un valor en la posición indicada del array representado por la key.
 * Devuelve true si el valor fue sustituido exitosamente.
 */
bool config_aux_replace_value_at(t_config* config, char* key, int position, char* new_value);

#endif /* CONFIG_AUX_H_ */
