#include "bitmap.h"

/**
 * @brief Persiste el estado actual del bitmap en memoria a su archivo en disco.
 * 
 * @param bitmap El bitmap a persistir.
 * @return true si la operación fue exitosa, false en caso de error.
 */
static bool _bitmap_persist(t_bitmap* bitmap) {
    FILE* f = fopen(bitmap->path, "rb+");
    if (!f) {
        loggear_error(logger, "No se pudo abrir el bitmap para actualizarlo en disco: %s", bitmap->path);
        return false;
    }
    fwrite(bitmap->bitarray->bitarray, 1, bitmap->bitarray->size, f);
    fclose(f);
    return true;
}
//_______________________________________BITMAP_______________________________________//


t_bitmap* create_bitmap(const char* bitmap_path, int num_bits) {
    int bitmap_bytes = (num_bits + 7) / 8;

    t_bitmap* bitmap = malloc(sizeof(t_bitmap));
    if (!bitmap) {
        perror("No se pudo reservar memoria para el bitmap");
        return NULL;
    }

    bitmap->cantidad_bits = num_bits;
    bitmap->path = strdup(bitmap_path);
    if (!bitmap->path) {
        perror("No se pudo duplicar el path del bitmap");
        free(bitmap);
        return NULL;
    }

    bitmap->buffer = calloc(1, bitmap_bytes);
    if (!bitmap->buffer) {
        perror("No se pudo reservar el buffer del bitmap");
        free(bitmap->path);
        free(bitmap);
        return NULL;
    }

    FILE* f = fopen(bitmap_path, "rb");
    if (!f) {
        perror("No se pudo abrir el bitmap para lectura");
        free(bitmap->buffer);
        free(bitmap->path);
        free(bitmap);
        return NULL;
    }

    size_t read_bytes = fread(bitmap->buffer, 1, bitmap_bytes, f);
    fclose(f);
    if (read_bytes < bitmap_bytes) {
        memset((char*)bitmap->buffer + read_bytes, 0, bitmap_bytes - read_bytes);
    }

    bitmap->bitarray = bitarray_create_with_mode(bitmap->buffer, bitmap_bytes, MSB_FIRST);
    if (!bitmap->bitarray) {
        perror("No se pudo crear el bitarray");
        free(bitmap->buffer);
        free(bitmap->path);
        free(bitmap);
        return NULL;
    }

    return bitmap;
}

t_bitmap* init_bitmap(const char* bitmap_path, int num_bits) {
    int bitmap_bytes = (num_bits + 7) / 8;

    FILE* f = fopen(bitmap_path, "wb");
    if (!f) {
        perror("No se pudo crear bitmap.bin");
        return NULL;
    }

    void* buffer = calloc(1, bitmap_bytes);
    if (!buffer) {
        perror("No se pudo reservar memoria para inicializar el bitmap");
        fclose(f);
        return NULL;
    }

    size_t written = fwrite(buffer, 1, bitmap_bytes, f);
    fclose(f);
    if (written != (size_t)bitmap_bytes) {
        perror("No se pudo escribir el contenido inicial del bitmap");
        free(buffer);
        return NULL;
    }

    free(buffer);
    return create_bitmap(bitmap_path, num_bits);
}


int bitmap_get_free_block(t_bitmap* bitmap) {
    if (!bitmap || !bitmap->bitarray) {
        return -1;
    }

    for (int i = 0; i < bitmap->cantidad_bits; i++) {
        if (bitmap_is_free(bitmap, i)) {
            bitmap_mark_used(bitmap, i);
            return i; // Devuelve el primer bloque libre encontrado
        }
    }

    return -1; // no hay espacio
}

bool bitmap_is_free(t_bitmap* bitmap, int bit) {
    if (!bitmap || !bitmap->bitarray) return false;
    if (bit < 0 || bit >= bitmap->cantidad_bits) return false;
    return !bitarray_test_bit(bitmap->bitarray, bit);
}

void bitmap_mark_used(t_bitmap* bitmap, int bit) {
    if (!bitmap || !bitmap->bitarray) return;
    if (bit < 0 || bit >= bitmap->cantidad_bits) return;
    bitarray_set_bit(bitmap->bitarray, bit); // Modifica en memoria
    _bitmap_persist(bitmap); // Persiste en disco
}

void bitmap_mark_free(t_bitmap* bitmap, int bit) {
    if (!bitmap || !bitmap->bitarray) return;
    if (bit < 0 || bit >= bitmap->cantidad_bits) return;
    bitarray_clean_bit(bitmap->bitarray, bit); // Modifica en memoria
    _bitmap_persist(bitmap); // Persiste en disco
}

//____________________________________END BITMAP_____________________________________//
