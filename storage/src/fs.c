#include "fs.h"

//static void crear_file_tag(char* base_path, char* file, char* tag);

fs_t* fs_init(char* mount_path, bool fresh_start) {
    
    paths_t paths;
    paths.mount_point = mount_path;
    paths.superblock_path = string_from_format("%s/superblock.config", mount_path);
    paths.files_path = string_from_format("%s/files", mount_path);
    paths.pysical_blocks_path = string_from_format("%s/physical_blocks", mount_path);
    paths.bitmap_path = string_from_format("%s/bitmap.bin", mount_path);
    paths.blocks_hash_index_path = string_from_format("%s/blocks_hash_index.config", mount_path);    

    loggear_info(logger, "Mount path. %s", paths.mount_point);
    loggear_info(logger, "Superblock path. %s", paths.superblock_path);

    t_config* config_sb = config_create(paths.superblock_path);

    if (config_sb == NULL) {
        // No existe superblock.config, no se puede inicializar FS
        return false;
    }

    fs_t* filesystem = malloc(sizeof(fs_t));
    filesystem->paths = paths;
    filesystem->fs_size = config_get_int_value(config_sb, "FS_SIZE");
    filesystem->block_size = config_get_int_value(config_sb, "BLOCK_SIZE");
    filesystem->num_blocks = filesystem->fs_size / filesystem->block_size;
    filesystem->bitmap = NULL;

    config_destroy(config_sb);

    if (fresh_start) {
        fresh_start_fs(filesystem);
    } else {
        //start_fs(filesystem);
    }

    return filesystem;
}

void fresh_start_fs(fs_t * filesystem) {
    delete_recursive_mount(filesystem);

    create_mount_point(filesystem);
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

void delete_recursive_mount(fs_t* filesystem) {

    if (!existe_dir(filesystem->paths.mount_point)) {
        return;
    }

    // 1. Borrar physical_blocks/
    char* physical_blocks_path = filesystem->paths.pysical_blocks_path;
    borrar_physical_blocks_dir(physical_blocks_path);

    // 2. Borrar files/
    char* files_path = filesystem->paths.files_path;
    borrar_files_dir(files_path);

    // 3. Borrar otros archivos en el mount_point
    char* bitmap_path = filesystem->paths.bitmap_path;
    unlink(bitmap_path);

    char* blocks_index_path = filesystem->paths.blocks_hash_index_path;
    unlink(blocks_index_path);

}

//_______________________________________CREADO_______________________________________//
void create_logical_blocks_dir(fs_t* filesystem, const char* base_path) {
    char path[512];
    sprintf(path, "%s/metadata.config", base_path);
    t_config* config_file = config_create(path);
    
    int tamanio = config_get_int_value(config_file, "TAMAÑO");
    const int size = filesystem->block_size;
    int cant_bloques = (tamanio + size - 1) / size;

    sprintf(path, "%s/logical_blocks/%06d.dat", base_path, cant_bloques);
    FILE* block_file = fopen(path, "wb");
    if (block_file) {
        fclose(block_file);
    } else {
        perror("Error creando archivo de bloque lógico");
    }
    
    // Obtener un bloque físico libre y crear un hard link
    char path_physical_block[512];
    int nro_bloque_libre = bitmap_get_free_block(filesystem->bitmap);
    sprintf(path_physical_block, "%s/block%04d.dat", filesystem->paths.pysical_blocks_path, nro_bloque_libre);
    link(path,path_physical_block);
    
    // Agregar el bloque a la lista de metadata.config
    char* nuevo_bloque_str = string_itoa(nro_bloque_libre);
    config_aux_add_value(config_file, "BLOCKS", nuevo_bloque_str);

    // Actualizar TAMAÑO
    int tamanio_actual = tamanio + size;
    config_set_value(config_file, "TAMAÑO", string_itoa(tamanio_actual));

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

void create_file(const char* file_path, const char* file, const char* tag) {
    char path[512];
    sprintf(path, "%s/%s", file_path, file);
    mkdir(path, 0777);

    create_tag(path, tag);
}

void formatear_disco(fs_t* filesystem) {

    mkdir(filesystem->paths.pysical_blocks_path, 0777);

    for (int i = 0; i < filesystem->num_blocks; i++) {
        char block_filename[512];
        sprintf(block_filename, "%s/block%04d.dat", filesystem->paths.pysical_blocks_path, i);
        FILE* block_file = fopen(block_filename, "wb");
        if (block_file) {
            // Inicializar el bloque con ceros
            char* empty_block = calloc(1, filesystem->block_size);
            fwrite(empty_block, 1, filesystem->block_size, block_file);
            free(empty_block);
            fclose(block_file);
        } else {
            perror("Error creando archivo de bloque físico");
        }
    }
}

void create_mount_point(fs_t* filesystem){

    if (!existe_dir(filesystem->paths.mount_point)) {
        return;
    }
    
    // Crear directorio mount_point
    mkdir(filesystem->paths.mount_point, 0777);

    // Crear physical_blocks/
    formatear_disco(filesystem); // Llamada a la función de formateo del disco

    // Crear files/
    mkdir(filesystem->paths.files_path, 0777);
    
    // Crear bitmap.bin
    filesystem->bitmap = init_bitmap(filesystem->paths.bitmap_path, filesystem->num_blocks);

    // Crear Archivo initial_file
    create_file(filesystem->paths.files_path, "initial_file", "BASE");
    char* path = string_from_format("%s/%s/%s", filesystem->paths.files_path, "initial_file", "BASE");
    create_logical_blocks_dir(filesystem, path);
    free(path);

    //TODO : COMMIT <initial_file>:<BASE>
    
    
    // Crear blocks_hash_index.config
    FILE* index = fopen(filesystem->paths.blocks_hash_index_path, "w");
    fclose(index);

}
