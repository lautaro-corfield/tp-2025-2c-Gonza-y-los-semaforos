#ifndef HASH_FILE_H_
#define HASH_FILE_H_
#include <commons/log.h>
#include <stddef.h>

/**
 * @brief Lee completamente un archivo y retorna su contenido.
 *
 * @param path Ruta del archivo.
 * @param length_out Si no es NULL se escribe el tamaño leído en bytes.
 * @return Buffer con el contenido. Debe liberarse con free(), o NULL ante error.
 */
void *read_file_content(const char *path, size_t *length_out);

/**
 * @brief Calcula el hash MD5 de un archivo utilizando commons/crypto.
 *
 * @param path Ruta del archivo.
 * @return Cadena hexadecimal con el hash. Debe liberarse con free(), o NULL ante error.
 */
char *hash_file_md5(const char *path);

#endif /* HASH_FILE_H_ */
