#ifndef BIT_MAP_H_
#define BIT_MAP_H_

#include <stdio.h>
#include <commons/collections/list.h>
#include <stdlib.h>     // malloc, calloc, free
#include <stdio.h>      // FILE, fopen, fwrite, etc (si los usás)
#include <commons/bitarray.h> // si usás la commons
#include <sys/stat.h>   // stat
#include <string.h>     // memset si lo usás

#include <utils/logger.h>

typedef struct bitmap {
    int cantidad_bits;
    void * buffer;
    t_bitarray* bitarray;
    char * path;
} t_bitmap;

extern t_logger * logger;

void bitmap_destroy(t_bitmap* bitmap);
t_bitmap* create_bitmap(const char* bitmap_path, int num_bits);
t_bitmap* init_bitmap(const char* bitmap_path, int num_bits);
t_list* bitmap_get_free_blocks(t_bitmap* bitmap, int num_blocks);

int bitmap_get_free_block(t_bitmap* bitmap);

bool bitmap_is_free(t_bitmap* bitmap, int bit);
void bitmap_mark_used(t_bitmap* bitmap, int bit);
void bitmap_mark_free(t_bitmap* bitmap, int bit);

#endif /* BIT_MAP_H_ */
