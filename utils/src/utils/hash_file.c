#include "hash_file.h"

#include <commons/crypto.h>
#include <stdio.h>
#include <stdlib.h>

void *read_file_content(const char *path, size_t *length_out) {
    if (path == NULL) {
        return NULL;
    }

    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }

    long file_size = ftell(file);
    if (file_size < 0) {
        fclose(file);
        return NULL;
    }

    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }

    size_t size = (size_t)file_size;
    size_t allocated = size == 0 ? 1 : size; // allow crypto on archivos vacíos

    void *buffer = malloc(allocated);
    if (buffer == NULL) {
        fclose(file);
        return NULL;
    }

    size_t read_bytes = size ? fread(buffer, 1, size, file) : 0;
    fclose(file);

    if (read_bytes != size) {
        free(buffer);
        return NULL;
    }

    if (length_out != NULL) {
        *length_out = size;
    }

    return buffer;
}

char *hash_file_md5(const char *path) {
    size_t file_size = 0;
    void *buffer = read_file_content(path, &file_size);
    if (buffer == NULL) {
        return NULL;
    }

    char *digest = crypto_md5(buffer, file_size);
    free(buffer);
    return digest;
}
