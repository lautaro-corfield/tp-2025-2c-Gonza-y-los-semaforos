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
    bool exists = false;

    for (int i = 0; i < list_size(values); i++) {
        if (strcmp(list_get(values, i), value) == 0) {
            exists = true;
            break;
        }
    }

    if (!exists) {
        list_add(values, string_duplicate(value));
        char* serialized = serialize_list_as_array(values);
        config_set_value(config, (char*) key, serialized);
        free(serialized);
    }

    list_destroy_and_destroy_elements(values, free);
    return !exists;
}

bool config_aux_remove_value(t_config* config, char* key, char* value) {
    t_list* values = get_config_list(config, key);
    bool removed = false;

    for (int i = 0; i < list_size(values); i++) {
        char* current = list_get(values, i);
        if (strcmp(current, value) == 0) {
            char* removed_value = list_remove(values, i);
            free(removed_value);
            removed = true;
            break;
        }
    }

    if (removed) {
        char* serialized = serialize_list_as_array(values);
        config_set_value(config, (char*) key, serialized);
        free(serialized);
    }

    list_destroy_and_destroy_elements(values, free);
    return removed;
}
