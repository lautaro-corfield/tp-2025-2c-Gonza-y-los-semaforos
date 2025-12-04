#ifndef FS_H_
#define FS_H_

#include <stdbool.h>
#include <utils/logger.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <utils/keys.h>
#include <pthread.h>

#include <commons/string.h>
#include <commons/config.h>
#include <commons/collections/list.h>
#include "bitmap.h"

#include "utils/config_aux.h"

typedef struct paths{
    char* mount_point;
    char* superblock_path;
    char* files_path;
    char* pysical_blocks_path;
    char* bitmap_path;
    char* blocks_hash_index_path;
} paths_t;

typedef struct file{
    char* name;
    t_list* tags;
    pthread_mutex_t mutex;
} t_file;

typedef struct tag{
    char* name;
    int bloques_asignados;
    t_list* bloques_logicos; // Lista de char* (paths de bloques lógicos)
    char * metadata_config_path;
} t_tag;

typedef struct filesystem{
    paths_t paths;
    int fs_size;
    int block_size;
    int num_blocks;
    int retardo_acceso_bloque;
    int retardo_operacion;
    t_bitmap* bitmap;
    pthread_mutex_t mutex_disco_fisico;
    t_list* files;
} fs_t;

extern t_logger * logger;
extern t_config * config;


void fs_destroy(fs_t* filesystem);
fs_t* fs_init(char* mount_path, bool fresh_start);

bool fresh_start_fs(fs_t * filesystem);
bool start_fs(fs_t * filesystem);

bool existe_dir(const char* path);
bool existe_archivo(const char* path);


//_______________________________________BORRADO_______________________________________//
/**  Estructura del Directorio de Files
 * borrar_files_dir()        // Borra todo /files/
 *  ├── borrar_file()        // Borra un File (ej. MATERIAS)
 *  │    ├── borrar_tag()    // Borra un Tag (ej. BASE)
 *  │    │    ├── borrar_logical_dir() // Borra logical_blocks y sus archivos
 *  │    │    └── borrar_metadata()
 *  │    └── rmdir(Tag)
 *  └── rmdir(File)
 */

void borrar_logical_dir(const char* base_path);
void borrar_tag(const char* base_path);
void borrar_file(const char* base_path);
void borrar_files_dir(const char* base_path);
/**
 * physical_blocks/
*/

void borrar_physical_blocks_dir(const char* base_path);

/** Estructura del Storage
 * storage/
 * ├── superblock.config
 * ├── bitmap.bin
 * ├── blocks_hash_index.config
 * ├── physical_blocks/             -> borrar_physical_blocks_dir()
 * └── files/                       -> borrar_files_dir()
*/

void delete_recursive_mount(fs_t* filesystem);

//_______________________________________CREADO_______________________________________//
bool create_logical_blocks_dir(int qc_id, fs_t* filesystem, const char* file_name, const char* tag_name);
char* create_logical_block(fs_t* filesystem, char* file_name, char* tag_name, int numero_bloque_logico, int numero_bloque_fisico);

void formatear_disco(fs_t* filesystem);
bool create_mount_point(fs_t* filesystem);

//_______________________________________TAG_______________________________________//

t_tag* _create_tag(char* name);
t_tag* create_tag(fs_t* filesystem,const char* file, const char* tag);
bool duplicate_tag(int qc_id, fs_t* filesystem, char* file_base, char* tag_base, char* tag_nuevo);
bool delete_tag(int qc_id, fs_t* filesystem, char* file, char* tag);
void _tag_add_block(t_tag* tag,const char* path);

void tag_add_path_config(t_tag* tag,const char* path);
t_tag* file_remove_tag(t_file* file, const char* tag_name);
//_______________________________________CREADO_______________________________________//

void _file_destroy(void* file_ptr);
bool create_file(fs_t* filesystem, const char* file_name, const char* tag_name);
t_file* _create_file(char* name);
void _file_add_tag(t_file* file, t_tag* tag);


//_______________________________________FUNCIONES_______________________________________//
t_tag* _file_get_tag(t_file* file, const char* tag_name);
t_file* _fs_get_file(fs_t* filesystem, const char* file_name);
void _fs_add_file(fs_t* filesystem, t_file* file);
bool commit(int qc_id, fs_t* filesystem, const char* file_name, const char* tag_name);
bool truncate_file(int qc_id, fs_t * filesystem, char* file, char* tag, int size);
bool write_block(int qc_id, fs_t* filesystem, char* file_name, char* tag_name, int numero_bloque_logico, char* data);
char* read_block(int qc_id, fs_t* filesystem, char* file_name, char* tag_name, int numero_bloque_logico);

char* obtener_ruta_archivo_fisico(fs_t * filesystem, int numero_bloque_fisico);
#endif /* FS_H_ */
