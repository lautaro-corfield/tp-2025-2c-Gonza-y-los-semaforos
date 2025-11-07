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

extern t_logger * logger;

bool fs_init(const char* mount_point, bool fresh_start);

void fresh_start_fs(const char* mount_point);


void borrar_logical_dir(const char* base_path);

void borrar_tag(const char* base_path);

void borrar_file(const char* base_path);

void borrar_files_dir(const char* base_path);



void borrar_physical_blocks_dir(const char* base_path);



bool existe_dir(const char* path);

void delete_recursive_mount(const char* mount_point);

#endif /* FS_H_ */
