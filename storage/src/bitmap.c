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


void bitmap_destroy(t_bitmap* bitmap){
    bitarray_destroy(bitmap->bitarray);
    free(bitmap->buffer);
    free(bitmap->path);
    free(bitmap);
}

t_bitmap* create_bitmap(const char* bitmap_path, int num_bits) {
    // Nota: Esta función está diseñada para LEER un bitmap existente desde un archivo.
    // No crea un archivo nuevo si no existe. Para eso está init_bitmap.

    // 1. Calcular cuántos bytes se necesitan para almacenar 'num_bits'.
    int bitmap_bytes = (num_bits + 7) / 8;

    // 2. Reservar memoria para la estructura administrativa del bitmap.
    t_bitmap* bitmap = malloc(sizeof(t_bitmap));
    if (!bitmap) {
        perror("No se pudo reservar memoria para el bitmap");
        return NULL;
    }

    // 3. Guardar la cantidad de bits y una copia del path del archivo.
    bitmap->cantidad_bits = num_bits;
    bitmap->path = strdup(bitmap_path);
    if (!bitmap->path) {
        perror("No se pudo duplicar el path del bitmap");
        free(bitmap);
        return NULL;
    }

    // 4. Reservar la memoria para el buffer que contendrá los bits leídos del disco.
    // Se usa calloc para que la memoria inicie en ceros.
    bitmap->buffer = calloc(1, bitmap_bytes);
    if (!bitmap->buffer) {
        perror("No se pudo reservar el buffer del bitmap");
        free(bitmap->path);
        free(bitmap);
        return NULL;
    }

    // 5. Intentar abrir el archivo del bitmap en modo "lectura binaria" (rb).
    FILE* f = fopen(bitmap_path, "rb");
    if (!f) {
        // ESCENARIO: El archivo NO existe o no se puede leer.
        // fopen devuelve NULL. Se limpia todo y se retorna error.
        perror("No se pudo abrir el bitmap para lectura");
        free(bitmap->buffer);
        free(bitmap->path);
        free(bitmap);
        return NULL;
    }

    // ESCENARIO: El archivo SÍ existe.
    // 6. Leer el contenido del archivo y volcarlo en nuestro buffer en memoria.
    size_t read_bytes = fread(bitmap->buffer, 1, bitmap_bytes, f);
    fclose(f);
    if (read_bytes < bitmap_bytes) {
        // Caso especial: el archivo en disco era más pequeño de lo esperado.
        // Rellenamos el resto del buffer con ceros para evitar datos basura.
        memset((char*)bitmap->buffer + read_bytes, 0, bitmap_bytes - read_bytes);
    }

    // 7. Crear la estructura t_bitarray de las commons.
    // Importante: esta función "envuelve" el buffer existente, no crea una copia.
    bitmap->bitarray = bitarray_create_with_mode(bitmap->buffer, bitmap_bytes, MSB_FIRST);
    if (!bitmap->bitarray) {
        perror("No se pudo crear el bitarray");
        free(bitmap->buffer);
        free(bitmap->path);
        free(bitmap);
        return NULL;
    }

    // 8. Devolver la estructura completa y lista para usar.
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

t_list* bitmap_get_free_blocks(t_bitmap* bitmap, int num_blocks){
    t_list* free_blocks = list_create();

    for (int i = 0;i < bitmap->cantidad_bits && list_size(free_blocks) < num_blocks; i++) {
        if (bitmap_is_free(bitmap, i)) {
            list_add(free_blocks, (void*)(intptr_t)i); // Almacenar el índice como puntero
        }
    }

    if (list_size(free_blocks) < num_blocks) {
        list_destroy(free_blocks);
        return list_create(); // No hay suficientes bloques libres
    }

    for (size_t i = 0; i < num_blocks; i++)
    {
        int block = (int)(intptr_t) list_get(free_blocks, i);
        bitmap_mark_used(bitmap, block);
    }
    
    return free_blocks;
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
