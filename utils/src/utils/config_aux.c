#include "config_aux.h"

#include <commons/collections/list.h>
#include <commons/string.h>
#include <stdlib.h>
#include <string.h>

static t_list* array_to_list(char** array) {
    t_list* values = list_create();

    if (array == NULL) {
        return values;
    }

    for (int i = 0; array[i] != NULL; i++) {
        list_add(values, string_duplicate(array[i]));
    }

    string_array_destroy(array);
    return values;
}

static char* serialize_list_as_array(t_list* values) {
    char* serialized = string_new();
    string_append(&serialized, "[");

    int size = list_size(values);
    for (int i = 0; i < size; i++) {
        char* value = list_get(values, i);
        string_append(&serialized, value);

        if (i < size - 1) {
            string_append(&serialized, ",");
        }
    }

    string_append(&serialized, "]");
    return serialized;
}

static t_list* get_config_list(t_config* config, char* key) {
    return array_to_list(config_get_array_value(config, key));
}

bool config_aux_add_value(t_config* config, char* key, char* value) {
    t_list* values = get_config_list(config, key);

    bool string_equals(void* element) {
        return strcmp(element, value) == 0;
    };

    bool exists = list_any_satisfy(values, string_equals);
    if (!exists) {
        list_add(values, string_duplicate(value));
        char* serialized = serialize_list_as_array(values);
        config_set_value(config, (char*) key, serialized);
        free(serialized);
    }

    list_destroy_and_destroy_elements(values, free);
    return !exists;
}

bool config_aux_push_value(t_config* config, char* key, char* value) {
    t_list* values = get_config_list(config, key);

    // Agregar al final sin verificar repetidos
    list_add(values, string_duplicate(value));

    // Serializar la lista y guardar en config
    char* serialized = serialize_list_as_array(values);
    config_set_value(config, key, serialized);
    free(serialized);

    list_destroy_and_destroy_elements(values, free);
    return true;
}


bool config_aux_remove_value(t_config* config, char* key, char* value) {
    t_list* values = get_config_list(config, key);
    int initial_count = list_size(values);

    bool string_equals(void* element) {
        return strcmp(element, value) == 0;
    };

    list_remove_and_destroy_by_condition(values, string_equals, free);

    bool removed = initial_count > list_size(values);
    if (removed) {
        char* serialized = serialize_list_as_array(values);
        config_set_value(config, (char*) key, serialized);
        free(serialized);
    }
    list_destroy_and_destroy_elements(values, free);
    return removed;
}

char* config_aux_get_value_at(t_config* config, char* key, int position) {
    t_list* values = get_config_list(config, key);
    char* value = NULL;

    if (position >= 0 && position < list_size(values)) {
        value = string_duplicate(list_get(values, position));
    }

    list_destroy_and_destroy_elements(values, free);
    return value;
}

bool config_aux_remove_value_at(t_config* config, char* key, int position) {
    t_list* values = get_config_list(config, key);
    bool removed = false;

    if (position >= 0 && position < list_size(values)) {
        list_remove_and_destroy_element(values, position, free);
        char* serialized = serialize_list_as_array(values);
        config_set_value(config, key, serialized);
        free(serialized);
        removed = true;
    }

    list_destroy_and_destroy_elements(values, free);
    return removed;
}

bool config_aux_replace_value_at(t_config* config, char* key, int position, char* new_value) {
    t_list* values = get_config_list(config, key);
    bool replaced = false;

    if (position >= 0 && position < list_size(values)) {
        list_replace_and_destroy_element(values, position, string_duplicate(new_value), free);
        char* serialized = serialize_list_as_array(values);
        config_set_value(config, key, serialized);
        free(serialized);
        replaced = true;
    }

    list_destroy_and_destroy_elements(values, free);
    return replaced;
}
