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

#include <commons/string.h>
#include <commons/config.h>
typedef struct paths{
    char* mount_point;
    char* superblock_path;
    char* files_path;
    char* pysical_blocks_path;
    char* bitmap_path;
    char* blocks_hash_index_path;
} paths_t;

extern paths_t paths;

extern int fs_size;
extern int block_size;
extern int num_blocks;

extern t_logger * logger;
extern t_config * config;

void init_bitmap(const char* bitmap_path);

bool fs_init(const char* mount_point, bool fresh_start);

void fresh_start_fs(const char* mount_point);

bool existe_dir(const char* path);

void init_mount_point(const char* mount_point);

void create_tag(const char* base_path, const char* tag);

void create_file(const char* mount_point, const char* file, const char* tag);

void borrar_logical_dir(const char* base_path);

void borrar_tag(const char* base_path);

void borrar_file(const char* base_path);

void borrar_files_dir(const char* base_path);

void borrar_physical_blocks_dir(const char* base_path);

void delete_recursive_mount(const char* mount_point);

#endif /* FS_H_ */
