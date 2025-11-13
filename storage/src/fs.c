#include "fs.h"

//static void crear_file_tag(char* base_path, char* file, char* tag);
void init_bitmap(const char* bitmap_path) {
    int bitmap_bytes = (num_blocks + 7) / 8;

    // Abrir archivo en modo binario de escritura (crea o sobreescribe)
    FILE* f = fopen(bitmap_path, "wb");
    if (!f) {
        perror("Error creando bitmap.bin");
        return;
    }

    // Crear buffer lleno de ceros
    unsigned char* zeros = calloc(1, bitmap_bytes);
    if (!zeros) {
        perror("Error reservando memoria para bitmap");
        fclose(f);
        return;
    }

    // Escribir en disco
    fwrite(zeros, 1, bitmap_bytes, f);

    free(zeros);
    fclose(f);

    printf("Bitmap inicializado con %d bytes (%d bloques libres)\n",
           bitmap_bytes, num_blocks);
}

bool fs_init(const char* mount_point, bool fresh_start) {

    t_config* config_sb = config_create(paths.superblock_path);

    if (config_sb == NULL) {
        // No existe superblock.config, no se puede inicializar FS
        return false;
    }

    fs_size = config_get_int_value(config_sb, "FS_SIZE");
    block_size = config_get_int_value(config_sb, "BLOCK_SIZE");
    num_blocks = fs_size / block_size;

    config_destroy(config_sb);

    if (fresh_start) {
        fresh_start_fs(mount_point);
    }

    return true;
}

void fresh_start_fs(const char* mount_point) {
    delete_recursive_mount(mount_point);

    init_mount_point(mount_point);
}


bool existe_dir(const char* path) {
    struct stat st;
    if (stat(path, &st) == -1) {
        return false;
    }
    return S_ISDIR(st.st_mode);
}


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

void borrar_logical_dir(const char* base_path) {
    DIR* dir = opendir(base_path);
    if (!dir) return;

    struct dirent* entry;
    char fullpath[512];

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        snprintf(fullpath, sizeof(fullpath), "%s/%s", base_path, entry->d_name);
        unlink(fullpath);  // Borra el bloque lógico (hard link)
        printf("  Eliminado bloque lógico: %s\n", fullpath);
    }

    closedir(dir);
    rmdir(base_path);
    printf("Eliminado directorio de bloques: %s\n", base_path);
}

void borrar_tag(const char* base_path) {
    
    // 1. Borrar logical_blocks/
    char path[512];
    snprintf(path, sizeof(path), "%s/logical_blocks", base_path);
    borrar_logical_dir(path);

    // 2. Borrar metadata.config
    snprintf(path, sizeof(path), "/%s/metadata.config", base_path);
    unlink(path);
    printf("  Eliminado metadata: %s\n", path);

    // 3. Borrar directorio del Tag
    rmdir(base_path);
    printf("Eliminado Tag: %s\n", base_path);
}

void borrar_file(const char* base_path) {

    DIR* dir = opendir(base_path);
    if (!dir) return;

    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", base_path, entry->d_name);

        // Cada entrada dentro del File es un Tag
        borrar_tag(path);
    }

    closedir(dir);
    rmdir(base_path);
    printf("Archivo (File) eliminado: %s\n", base_path);
}

void borrar_files_dir(const char* base_path) {
    DIR* dir = opendir(base_path);
    if (!dir) return;

    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        char path[512];
        snprintf(path, sizeof(path), "%s/%s", base_path, entry->d_name);

        borrar_file(path);
    }

    closedir(dir);
    rmdir(base_path);
    printf("Todos los Files eliminados.\n");
}

/**
 * physical_blocks/
*/

void borrar_physical_blocks_dir(const char* base_path) {
    DIR* dir = opendir(base_path);
    if (!dir) {
        // No existe todavía, no hay nada que borrar
        return;
    }

    struct dirent* entry;
    char fullpath[512];

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        snprintf(fullpath, sizeof(fullpath), "%s/%s",base_path, entry->d_name);
        if (unlink(fullpath) != 0)
            perror("Error eliminando bloque físico");
    }

    closedir(dir);
    rmdir(base_path);
    printf("Bloques físicos eliminados.\n");
}

/** Estructura del Storage
 * storage/
 * ├── superblock.config
 * ├── bitmap.bin
 * ├── blocks_hash_index.config
 * ├── physical_blocks/             -> borrar_physical_blocks_dir()
 * └── files/                       -> borrar_files_dir()
*/

void delete_recursive_mount(const char* mount_point) {

    if (!existe_dir(mount_point)) {
        return;
    }

    // 1. Borrar physical_blocks/
    char physical_blocks_path[512];
    sprintf(physical_blocks_path, "%s/physical_blocks", mount_point);
    borrar_physical_blocks_dir(physical_blocks_path);

    // 2. Borrar files/
    char files_path[512];
    sprintf(files_path, "%s/files", mount_point);
    borrar_files_dir(files_path);

    // 3. Borrar otros archivos en el mount_point
    char bitmap_path[512];
    sprintf(bitmap_path, "%s/bitmap.bin", mount_point);
    unlink(bitmap_path);

    char blocks_index_path[512];
    sprintf(blocks_index_path, "%s/blocks_hash_index.config", mount_point);
    unlink(blocks_index_path);

}

//_______________________________________CREADO_______________________________________//
void create_logical_blocks_dir(const char* base_path) {
    char path[512];
    sprintf(path, "%s/metadata.config", base_path);
    t_config* config_file = config_create(path);
    
    int numero_bloque = config_get_int_value(config_file, "TAMAÑO");

    sprintf(path, "%s/logical_blocks/%06d.dat", base_path, numero_bloque);
    FILE* block_file = fopen(path, "wb");
    if (block_file) {
        fclose(block_file);
    } else {
        perror("Error creando archivo de bloque lógico");
    }
    char path_physical_block[512];
    //TODO : Link with free block from bitmap
    numero_bloque++;
    config_set_value(config_file, "TAMAÑO", string_itoa(numero_bloque));
    config_save(config_file);
    config_destroy(config_file);
    
}

void create_tag(const char* base_path, const char* tag) {
    char path[512];
    // Crear directorio del Tag
    sprintf(path, "%s/%s", base_path, tag);
    mkdir(path, 0777);

    // Crear logical_blocks/
    sprintf(path, "%s/%s/logical_blocks", base_path, tag);
    mkdir(path, 0777);

    // Crear metadata.config
    sprintf(path, "%s/%s/metadata.config", base_path, tag);
    FILE* meta = fopen(path, "w");
    fprintf(meta, "TAMAÑO=0\nBLOCKS=[]\nESTADO=WORK_IN_PROGRESS\n");
    fclose(meta);
}

void create_file(const char* mount_point, const char* file, const char* tag) {
    char path[512];
    sprintf(path, "%s/files/%s", mount_point, file);
    mkdir(path, 0777);

    create_tag(path, tag);
}

void formatear_disco(const char* physical_blocks_path) {
    mkdir(physical_blocks_path, 0777);

    for (int i = 0; i < num_blocks; i++) {
        char block_filename[512];
        sprintf(block_filename, "%s/block%04d.dat", physical_blocks_path, i);
        FILE* block_file = fopen(block_filename, "wb");
        if (block_file) {
            // Inicializar el bloque con ceros
            char* empty_block = calloc(1, block_size);
            fwrite(empty_block, 1, block_size, block_file);
            free(empty_block);
            fclose(block_file);
        } else {
            perror("Error creando archivo de bloque físico");
        }
    }
}

void init_mount_point(const char* mount_point){

    if (!existe_dir(mount_point)) {
        return;
    }
    
    // Crear directorio mount_point
    mkdir(mount_point, 0777);

    // Crear physical_blocks/
    char* path = string_from_format("%s/physical_blocks", mount_point);
    formatear_disco(path); // Llamada a la función de formateo del disco
    free(path);

    // Crear files/
    path = string_from_format("%s/files", mount_point);
    mkdir(path, 0777);
    free(path);
    
    // Crear Archivo initial_file
    create_file(mount_point, "initial_file", "BASE");
    path = string_from_format("%s/files/%s/%s", mount_point, "initial_file", "BASE");
    create_logical_blocks_dir(path);
    free(path);

    // Crear bitmap.bin
    path = string_from_format("%s/bitmap.bin", mount_point);
    init_bitmap(path);
    free(path);


    // Crear blocks_hash_index.config
    path = string_from_format("%s/blocks_hash_index.config", mount_point);
    FILE* index = fopen(path, "w");
    fclose(index);
    free(path);
}

