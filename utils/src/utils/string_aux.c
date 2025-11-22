#include "string_aux.h"

char* string_format_new(const char* format, ...) {
    va_list args;

    // Primera pasada: determinar el tamaño necesario
    va_start(args, format);
    // vsnprintf con buffer NULL y tamaño 0 devuelve la cantidad de caracteres que se habrían escrito.
    int length = vsnprintf(NULL, 0, format, args);
    va_end(args);

    if (length < 0) {
        return NULL; // Error de codificación en el formato
    }

    // Reservar memoria (+1 para el carácter nulo)
    char* result = malloc(length + 1);
    if (result == NULL) {
        return NULL; // Falló la alocación
    }

    // Segunda pasada: formatear la cadena en el buffer recién creado
    va_start(args, format);
    vsnprintf(result, length + 1, format, args);
    va_end(args);

    return result;
}