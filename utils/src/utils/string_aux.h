#ifndef STRING_AUX_H_
#define STRING_AUX_H_

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Crea una nueva cadena formateada a partir de un número variable de argumentos, similar a asprintf.
 * 
 * @param format La cadena de formato, compatible con printf.
 * @param ... Los argumentos para la cadena de formato.
 * @return Un puntero a una nueva cadena con el resultado, o NULL si falla la alocación. El llamador es responsable de liberar esta memoria.
 */
char* string_format_new(const char* format, ...);

#endif /* STRING_AUX_H_ */