#include "fs.h"
#include <utils/hash_file.h>

/**
 * @brief Extrae el número de bloque desde su nombre de archivo.
 * 
 * @param block_filename El nombre del archivo (ej. "block0042.dat").
 * @return El número de bloque como un entero (ej. 42), o -1 si el formato es incorrecto.
 */
static int get_block_number_from_name(const char* block_filename) {
    int block_number;
    if (sscanf(block_filename, "block%d.dat", &block_number) == 1) {
        return block_number;
    }
    return -1; 
}

void fs_destroy(fs_t* filesystem){
    //delete_recursive_mount(filesystem); No se debe eliminar archivos, sino solo liberar memoria
    bitmap_destroy(filesystem->bitmap);
    list_destroy_and_destroy_elements(filesystem->files, _file_destroy);
    pthread_mutex_destroy(&filesystem->mutex_disco_fisico);
    free(filesystem);
}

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
        return NULL;
    }

    fs_t* filesystem = malloc(sizeof(fs_t));
    filesystem->paths = paths;
    filesystem->fs_size = config_get_int_value(config_sb, KEY_FS_SIZE);
    filesystem->block_size = config_get_int_value(config_sb, KEY_BLOCK_SIZE);
    filesystem->num_blocks = filesystem->fs_size / filesystem->block_size;
    filesystem->bitmap = NULL;
    filesystem->files = list_create();
    filesystem->retardo_operacion = config_get_int_value(config, KEY_RETARDO_OPERACION) * 1000;
    filesystem->retardo_acceso_bloque = config_get_int_value(config, KEY_RETARDO_ACCESO_BLOQUE) * 1000;
    pthread_mutex_init(&filesystem->mutex_disco_fisico, NULL);

    config_destroy(config_sb);

    bool start_ok;
    if (fresh_start) {
        start_ok = fresh_start_fs(filesystem);
    } else {
        start_ok = start_fs(filesystem);
    }

    if (!start_ok) {
        free(filesystem);
        return NULL;
    }

    return filesystem;
}

bool fresh_start_fs(fs_t * filesystem) {
    delete_recursive_mount(filesystem);

    return create_mount_point(filesystem);

}

bool start_fs(fs_t * filesystem){
    // --- 1. Verificaciones Preliminares ---
    // Se asegura de que la estructura de directorios base y el archivo del bitmap existan.
    // Si alguno falta, no se puede continuar porque el FS está corrupto o incompleto.
    if (!existe_dir(filesystem->paths.mount_point)) return false;
    if (!existe_dir(filesystem->paths.pysical_blocks_path)) return false;
    if (!existe_dir(filesystem->paths.files_path)) return false;
    if (!existe_archivo(filesystem->paths.bitmap_path)) return false;

    // --- 2. Carga del Bitmap ---
    // Lee el archivo 'bitmap.bin' del disco y carga su contenido en la estructura
    // en memoria 'filesystem->bitmap'.
    filesystem->bitmap = create_bitmap(filesystem->paths.bitmap_path, filesystem->num_blocks);
    if (filesystem->bitmap == NULL) return false;

    // --- 3. Mapeo de la Estructura Lógica (Files y Tags) ---
    // Se recorre el directorio 'files/' para reconstruir la lista de 't_file' en memoria.
    DIR* dir_files = opendir(filesystem->paths.files_path);
    if (!dir_files) return false;

    struct dirent* entry;
    // Itera sobre cada entrada en el directorio 'files/'. Cada subdirectorio es un 'File'.
    while ((entry = readdir(dir_files)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        // --- 3.1. Procesar un 'File' ---
        // Crea la ruta completa al directorio del File (ej: ".../mount/files/arch1").
        char* file_path = string_from_format("%s/%s", filesystem->paths.files_path, entry->d_name);
        // Crea la estructura en memoria 't_file' para este File.
        t_file* file = _create_file(entry->d_name);

        // Abre el directorio del File para leer sus Tags.
        DIR* dir_file = opendir(file_path);
        if (!dir_file) {
            free(file_path);
            continue;
        }

        // Itera sobre cada entrada en el directorio del File. Cada subdirectorio es un 'Tag'.
        struct dirent* tag_entry;
        while ((tag_entry = readdir(dir_file)) != NULL) {
            if (strcmp(tag_entry->d_name, ".") == 0 || strcmp(tag_entry->d_name, "..") == 0)
                continue;

            // --- 3.2. Procesar un 'Tag' ---
            // Crea la ruta completa al directorio del Tag (ej: ".../files/arch1/tag_1").
            char* tag_path = string_from_format("%s/%s", file_path, tag_entry->d_name);
            // Crea la estructura en memoria 't_tag' para este Tag.
            t_tag* tag = _create_tag(tag_entry->d_name);

            // --- 3.3. Cargar Bloques Lógicos del Tag ---
            // Lee el 'metadata.config' de este Tag para reconstruir su lista de bloques lógicos.
            char* metadata_path = string_from_format("%s/metadata.config", tag_path);
            tag->metadata_config_path = strdup(metadata_path);
            t_config* config_tag = config_create(metadata_path);
            if (config_tag) {
                // Obtiene la cantidad de bloques para saber cuántos archivos de bloques lógicos buscar.
                int blocks_count = config_get_int_value(config_tag, "TAMAÑO") / filesystem->block_size;
                for (int i = 0; i < blocks_count; i++) {

                    // Reconstruye la ruta a cada archivo de bloque lógico (ej: ".../logical_blocks/000000.dat").
                    char* block_logical_path = string_from_format("%s/logical_blocks/%06d.dat", tag_path, i);
                    // Agrega la ruta a la lista en memoria 'tag->bloques_logicos'.
                    list_add(tag->bloques_logicos, block_logical_path);
                    tag->bloques_asignados++;
                }
                config_destroy(config_tag);
            }
            free(metadata_path);
            // Asocia el Tag recién cargado con su File correspondiente.
            list_add(file->tags, tag);
            free(tag_path);
        }
        closedir(dir_file);

        // Agrega el File (con todos sus Tags ya cargados) a la lista principal del filesystem.
        _fs_add_file(filesystem, file);
        free(file_path);
    }
    closedir(dir_files);

    // --- 4. Finalización Exitosa ---
    // Si todo salió bien, devuelve TRUE.
    return true;
}


bool existe_dir(const char* path) {
    struct stat st;
    if (stat(path, &st) == -1) {
        return false;
    }
    return S_ISDIR(st.st_mode);
}

bool existe_archivo(const char* path) {
    struct stat st;
    if (stat(path, &st) == -1) {
        return false;
    }
    return S_ISREG(st.st_mode);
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

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        char* fullpath = string_from_format("%s/%s", base_path, entry->d_name);
        unlink(fullpath);  // Borra el bloque lógico (hard link)
        loggear_info(logger, "Eliminado bloque lógico: %s", fullpath);
        free(fullpath);
    }

    closedir(dir);
    rmdir(base_path);
    loggear_info(logger, "Directorio de bloques eliminado: %s", base_path);
}

void borrar_tag(const char* base_path) {
    
    // 1. Borrar logical_blocks/
    char* path = string_from_format("%s/logical_blocks", base_path);
    borrar_logical_dir(path);
    free(path);

    // 2. Borrar metadata.config
    path = string_from_format("%s/metadata.config", base_path);
    unlink(path);
    loggear_info(logger, "Metadata eliminada: %s", path);
    free(path);


    // 3. Borrar directorio del Tag
    rmdir(base_path);
    loggear_info(logger, "Tag eliminado: %s", base_path);
}

void borrar_file(const char* base_path) {

    DIR* dir = opendir(base_path);
    if (!dir) return;

    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        
        char* path = string_from_format("%s/%s", base_path, entry->d_name);

        // Cada entrada dentro del File es un Tag
        borrar_tag(path);
        free(path);
    }

    closedir(dir);
    rmdir(base_path);
    loggear_info(logger, "Archivo (File) eliminado: %s", base_path);
}

void borrar_files_dir(const char* base_path) {
    DIR* dir = opendir(base_path);
    if (!dir) return;

    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        char* path = string_from_format("%s/%s", base_path, entry->d_name);

        borrar_file(path);
        free(path);
    }

    closedir(dir);
    rmdir(base_path);
    loggear_info(logger, "Directorio de Files eliminado.");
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

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        char* fullpath = string_from_format("%s/%s", base_path, entry->d_name);
        if (unlink(fullpath) != 0)
            perror("Error eliminando bloque físico");
        free(fullpath);
    }

    closedir(dir);
    rmdir(base_path);
    loggear_info(logger, "Bloques físicos eliminados.");
    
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
bool create_logical_blocks_dir(int qc_id, fs_t* filesystem, const char* file_name, const char* tag_name) {
    char* tag_path = string_from_format("%s/%s/%s", filesystem->paths.files_path, file_name, tag_name);
    char* metadata_path = string_from_format("%s/metadata.config", tag_path);
    char* logical_block_path;
    
    t_tag* tag = _file_get_tag(_fs_get_file(filesystem, file_name), tag_name);

    if (tag == NULL)
    {
        loggear_error(logger, "La tag %s no existe en el archivo %s.", tag_name, file_name);
        return false;
    }

    t_config* config_file = config_create(metadata_path);
    
    int tamanio = config_get_int_value(config_file, "TAMAÑO");
    const int size = filesystem->block_size;
    int cant_bloques = (tamanio + size - 1) / size;


    // Obtener un bloque físico libre y crear un hard link
    int nro_bloque_libre = bitmap_get_free_block(filesystem->bitmap);

    loggear_info(logger, "##QC %d - Bloque Físico Reservado - Número de Bloque: %d", qc_id, nro_bloque_libre);


    logical_block_path = create_logical_block(filesystem, (char*) file_name,(char*) tag_name, cant_bloques, nro_bloque_libre);

    if (logical_block_path == NULL){
        return false;
    }

    loggear_info(logger, "##QC %d - %s:%s Se agregó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_name, tag_name, cant_bloques , nro_bloque_libre);

    // Agregar el bloque a la lista de metadata.config
    char* nuevo_bloque_str = string_itoa(nro_bloque_libre);
    config_aux_add_value(config_file, "BLOCKS", nuevo_bloque_str);

    // Actualizar TAMAÑO
    int tamanio_actual = tamanio + size;
    config_set_value(config_file, "TAMAÑO", string_itoa(tamanio_actual));

    config_save(config_file);
    config_destroy(config_file);

    free(tag_path);
    free(metadata_path);
    free(logical_block_path);

    return true;
}

char* create_logical_block(fs_t* filesystem, char* file_name, char* tag_name, int numero_bloque_logico, int numero_bloque_fisico){
    char* logical_block_path = string_from_format("%s/%s/%s/logical_blocks/%06d.dat",filesystem->paths.files_path, file_name, tag_name, numero_bloque_logico);
    char* physical_block_path = obtener_ruta_archivo_fisico(filesystem, numero_bloque_fisico);
    int resultado = link(physical_block_path, logical_block_path);
    free(physical_block_path);
    if (resultado == 0) {
        t_tag * tag = _file_get_tag( _fs_get_file(filesystem, file_name), tag_name);
        tag->bloques_asignados += 1;
        _tag_add_block(tag, logical_block_path);
        return logical_block_path;
    }
    loggear_error(logger, "Error creando archivo de bloque lógico");
    return NULL;
}

void formatear_disco(fs_t* filesystem) {

    mkdir(filesystem->paths.pysical_blocks_path, 0777);

    for (int i = 0; i < filesystem->num_blocks; i++) {
        char* block_filename = string_from_format("%s/block%04d.dat", filesystem->paths.pysical_blocks_path, i);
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
        free(block_filename);
    }
}

bool create_mount_point(fs_t* filesystem){

    if (!existe_dir(filesystem->paths.mount_point)) {
        return false;
    }
    
    // Crear directorio mount_point
    mkdir(filesystem->paths.mount_point, 0777);

    // Crear physical_blocks/
    formatear_disco(filesystem); // Llamada a la función de formateo del disco

    // Crear files/
    mkdir(filesystem->paths.files_path, 0777);
    
    // Crear bitmap.bin
    filesystem->bitmap = init_bitmap(filesystem->paths.bitmap_path, filesystem->num_blocks);
    if (filesystem->bitmap == NULL)
    {
        return false;
    }
    
    // Crear blocks_hash_index.config
    FILE* index = fopen(filesystem->paths.blocks_hash_index_path, "w");
    fclose(index);

    // Crear Archivo initial_file
    if (!create_file(filesystem, "initial_file", "BASE")) return false;
    
    if (!create_logical_blocks_dir(-1,filesystem, "initial_file", "BASE")) return false;
    
    if (!commit(-1, filesystem, "initial_file", "BASE")) return false;

    return true;
}


//_______________________________________TAG_______________________________________//
void _tag_destroy(void* tag_ptr) {
    t_tag* tag = (t_tag*)tag_ptr;
    list_destroy_and_destroy_elements(tag->bloques_logicos, free);
    free(tag->name);
    free(tag->metadata_config_path);
    free(tag);
}

t_tag* _create_tag(char* name) {
    t_tag* tag = malloc(sizeof(t_tag));
    tag->name = strdup(name);
    tag->bloques_asignados = 0;
    tag->bloques_logicos = list_create();
    return tag;
}

t_tag* create_tag(fs_t* filesystem,const char* file, const char* tag) {
    t_file* file_struct = _fs_get_file(filesystem, file);

    if (file_struct == NULL)
    {
        loggear_error(logger,"No existe el archivo.");
        return false;
    }
    
    t_tag* tag_struct = _file_get_tag(file_struct, tag);

    if (tag_struct != NULL)
    {
        loggear_error(logger,"El tag ya existe en el archivo.");
        return false;
    }

    char* path;

    // Crear directorio del Tag
    path = string_from_format("%s/%s/%s",filesystem->paths.files_path, file, tag);
    mkdir(path, 0777);

    // Crear logical_blocks/
    char* logical_blocks_path = string_from_format("%s/logical_blocks", path);
    mkdir(logical_blocks_path, 0777);
    free(logical_blocks_path);

    tag_struct =  _create_tag((char*)tag);

    _file_add_tag(file_struct,tag_struct);

    // Crear metadata.config
    char* metadata_path = string_from_format("%s/metadata.config", path);
    FILE* meta = fopen(metadata_path, "w");
    if (meta) {
        fprintf(meta, "TAMAÑO=0\nBLOCKS=[]\nESTADO=WORK_IN_PROGRESS\n");
        fclose(meta);
        tag_add_path_config(tag_struct, metadata_path);
    }
    
    free(metadata_path);
    free(path);

    return tag_struct;
}

bool duplicate_tag(int qc_id, fs_t* filesystem, char* file_base, char* tag_base, char* tag_nuevo){
    t_file* file = _fs_get_file(filesystem, file_base);
    if (file == NULL)
    {
        loggear_error(logger,"No existe el archivo base.");
        return false;
    }

    pthread_mutex_lock(&file->mutex);

    t_tag* tag_referencia = _file_get_tag(file, tag_base);
    if (tag_referencia == NULL)
    {
        loggear_error(logger,"El tag base no existe en el archivo.");
        pthread_mutex_unlock(&file->mutex);
        return false;
    }
    
    t_tag* tag_nuevo_struct = _file_get_tag(file, tag_nuevo);
    if (tag_nuevo_struct != NULL)
    {
        loggear_error(logger,"La tag nuevo ya existe en el archivo.");
        pthread_mutex_unlock(&file->mutex);
        return false;
    }

    //char* path_file_base = string_from_format("%s/%s", filesystem->paths.files_path, file_base);
    tag_nuevo_struct = create_tag(filesystem, file_base, tag_nuevo);

    if (tag_nuevo_struct == NULL){
        pthread_mutex_unlock(&file->mutex);
        return false;
    }

    t_config* config_file_tag_referencia = config_create(tag_referencia->metadata_config_path);
    

    for (size_t i = 0; i < tag_referencia->bloques_asignados; i++)
    {
        char* numero_bloque_fisico = config_aux_get_value_at(config_file_tag_referencia,"BLOCKS", i);
        char* logical_block_path = create_logical_block(filesystem, file_base, tag_nuevo, i, atoi(numero_bloque_fisico));

            
        loggear_info(logger, "##QC %d - %s:%s Se agregó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_base, tag_nuevo, i, atoi(numero_bloque_fisico));

        free(numero_bloque_fisico);
        if (logical_block_path == NULL){
            pthread_mutex_unlock(&file->mutex);
            return false;
        }
        free(logical_block_path);
    }

    char* tam_tag_referencia = config_get_string_value(config_file_tag_referencia, "TAMAÑO");
    char* lista_bloques_fisicos = config_get_string_value(config_file_tag_referencia, "BLOCKS");

    t_config * metadata_config_tag = config_create(tag_nuevo_struct->metadata_config_path); 
    config_set_value(metadata_config_tag, "TAMAÑO", tam_tag_referencia);    
    config_set_value(metadata_config_tag, "BLOCKS", lista_bloques_fisicos);
    config_set_value(metadata_config_tag, "ESTADO", "WORK_IN_PROGRESS");


    config_save(metadata_config_tag);
    config_destroy(metadata_config_tag);
    config_destroy(config_file_tag_referencia);

    pthread_mutex_unlock(&file->mutex);

    return true;
}

bool truncate_file(int qc_id, fs_t * filesystem, char* file_name, char* tag_name, int size){
    t_file* file = _fs_get_file(filesystem, file_name);
    if (file == NULL)
    {
        loggear_error(logger, "No existe el archivo base.");
        return false;
    }

    pthread_mutex_lock(&file->mutex);

    t_tag* tag = _file_get_tag(file, tag_name);
    if (tag == NULL)
    {
        loggear_error(logger, "El tag base no existe en el archivo.");
        pthread_mutex_unlock(&file->mutex);
        return false;
    }

    t_config* config_file = config_create(tag->metadata_config_path);

    if (strcmp(config_get_string_value(config_file, "ESTADO"), "COMMITED") == 0){
        loggear_error(logger, "## TRUNCATE NO PERMITIDO %s:%s se encuentra COMMITED", file_name, tag_name);
        pthread_mutex_unlock(&file->mutex);
        return false;
    }

    int cantidad_necesaria = (size / filesystem->block_size) - tag->bloques_asignados;

    if (tag->bloques_asignados == cantidad_necesaria){
        pthread_mutex_unlock(&file->mutex);
        return true;
    }

    t_config * metadata_config = config_create(tag->metadata_config_path);
    config_set_value(metadata_config, "TAMAÑO", string_itoa(size));

    if (cantidad_necesaria > 0){    //Aumentar cantidad de bloques

        char * bloque_fisico_inicial = string_from_format("%s/block%04d.dat", filesystem->paths.pysical_blocks_path, 0);
        int nro_bloque_inicial = tag->bloques_asignados;
        int nro_bloque_final = cantidad_necesaria + tag->bloques_asignados;

        for (size_t i = nro_bloque_inicial; i < nro_bloque_final; i++){

            char* logical_block_path = create_logical_block(filesystem, file_name, tag_name, i, 0);
            
            if (logical_block_path == NULL){
                config_destroy(metadata_config);
                pthread_mutex_unlock(&file->mutex);
                return false;
            }
            
            loggear_info(logger, "##QC %d - %s:%s Se agregó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_name, tag_name, i, 0);
            
            config_aux_push_value(metadata_config, "BLOCKS", "0");
            free(logical_block_path);
        }

        free(bloque_fisico_inicial);

    } else{     //Reducir la cantidad de bloques
        int cantidad_a_reducir = cantidad_necesaria * -1;

        t_list* indice_bloques_liberar = list_create();

        while (cantidad_a_reducir > 0){
            t_tag* tag = _file_get_tag(file, tag_name);
            int posicion = list_size(tag->bloques_logicos) - 1;
            char* bloque_logico_path = list_get(tag->bloques_logicos, posicion);

            struct stat file_stat;
            
            if (unlink(bloque_logico_path) < 0){
                loggear_error(logger, "Error al eliminar el bloque lógico");
                config_destroy(metadata_config);
                pthread_mutex_unlock(&file->mutex);
                return false;
            }

            char * posicion_bitmap = config_aux_get_value_at(metadata_config, "BLOCKS", posicion);

            loggear_info(logger, "##QC %d - %s:%s Se eliminó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_name, tag_name, posicion , atoi(posicion_bitmap));
            
            stat(bloque_logico_path, &file_stat);
            
            if (file_stat.st_nlink == 1){
                //Es solo el directorio que apunta al inodo de bloque_logico_path, entonces lo libero en bitmap
                list_add(indice_bloques_liberar, posicion_bitmap);
            } else {
                free(posicion_bitmap);
            }

            char* path_logico = list_remove(tag->bloques_logicos, posicion);

            free(path_logico);

            config_aux_remove_value_at(metadata_config, "BLOCKS", posicion);

            cantidad_a_reducir--;
            tag->bloques_asignados--;
        }

        pthread_mutex_lock(&filesystem->mutex_disco_fisico);
        for (int i = 0; i < list_size(indice_bloques_liberar); i++){
            char* posicion_bitmap = list_get(indice_bloques_liberar, i);
            bitmap_mark_free(filesystem->bitmap, atoi(posicion_bitmap));
            loggear_info(logger, "##QC %d - Bloque Físico Liberado - Número de Bloque: %s", qc_id, posicion_bitmap);
        } 
        pthread_mutex_unlock(&filesystem->mutex_disco_fisico);
        
        list_destroy_and_destroy_elements(indice_bloques_liberar, free);
    }

    config_save(metadata_config);
    config_destroy(metadata_config);

    pthread_mutex_unlock(&file->mutex);
    return true;
}

char* obtener_ruta_archivo_fisico(fs_t * filesystem, int numero_bloque_fisico){
    return string_from_format("%s/block%04d.dat", filesystem->paths.pysical_blocks_path, numero_bloque_fisico);
}

void _tag_add_block(t_tag* tag,const char* path){
    list_add(tag->bloques_logicos, strdup(path));
}

void tag_add_path_config(t_tag* tag,const char* path){
    tag->metadata_config_path = strdup(path);
}


//_______________________________________FILE_______________________________________//
void _file_destroy(void* file_ptr) {
    t_file* file = (t_file*)file_ptr;
    pthread_mutex_destroy(&file->mutex);
    list_destroy_and_destroy_elements(file->tags, _tag_destroy);
    free(file->name);
    free(file);
}

bool create_file(fs_t* filesystem, const char* file_name, const char* tag_name) {
    char* path = string_from_format("%s/%s", filesystem->paths.files_path, file_name);
    if (!path) return false;
    mkdir(path, 0777);

    t_file* file = _create_file((char*)file_name);
    _fs_add_file(filesystem, file);

    t_tag* tag = create_tag(filesystem, file_name, tag_name);
    if (tag == NULL)
    {
        return false;
    }
    
    free(path);
    

    return true;
}

t_file* _create_file(char* name) {
    t_file* file = malloc(sizeof(t_file));
    pthread_mutex_init(&file->mutex, NULL);
    file->name = strdup(name);
    file->tags = list_create();
    return file;
}

void _file_add_tag(t_file* file, t_tag* tag) {
    list_add(file->tags, tag);
}

t_tag* _file_get_tag(t_file* file, const char* tag_name) {
    bool match_tag(void* t) {
        t_tag* tag = (t_tag*)t;
        return strcmp(tag->name, tag_name) == 0;
    }

    return list_find(file->tags, match_tag);
}

t_file* _fs_get_file(fs_t* filesystem, const char* file_name) {
    bool match_file(void* f) {
        t_file* file = (t_file*)f;
        return strcmp(file->name, file_name) == 0;
    }

    return list_find(filesystem->files, match_file);
}

void _fs_add_file(fs_t* filesystem, t_file* file) {
    list_add(filesystem->files, file);
}

t_tag* file_remove_tag(t_file* file, const char* tag_name){
    t_tag* tag_a_eliminar = _file_get_tag(file, tag_name);
    list_remove_element(file->tags, tag_a_eliminar);
    return tag_a_eliminar;
}

//_______________________________________FUNCIONES_______________________________________//

bool commit(int qc_id, fs_t* filesystem, const char* file_name, const char* tag_name){

    t_file* file = _fs_get_file(filesystem, file_name);

    if (file == NULL)
    {
        loggear_error(logger, "El archivo %s no existe en el sistema.", file_name);
        return false;
    }

    pthread_mutex_lock(&file->mutex);
    pthread_mutex_lock(&filesystem->mutex_disco_fisico);

    t_tag* tag = _file_get_tag(file, tag_name);

    if (tag == NULL)
    {
        loggear_error(logger, "La tag %s no existe en el archivo %s.", tag_name, file_name);
        pthread_mutex_unlock(&file->mutex);
        pthread_mutex_unlock(&filesystem->mutex_disco_fisico);
        return false;
    }

    char* path_config = string_from_format("%s/%s/%s/metadata.config", filesystem->paths.files_path, file_name, tag_name);
    if (!path_config) return false;


    t_config* config_file = config_create(path_config);

    if (strcmp(config_get_string_value(config_file, "ESTADO"), "COMMITED") == 0){
        pthread_mutex_unlock(&file->mutex);
        pthread_mutex_unlock(&filesystem->mutex_disco_fisico);
    
        return true;
    }

    t_config* hashes = config_create(filesystem->paths.blocks_hash_index_path);

    int tam = list_size(tag->bloques_logicos);
    for (size_t i = 0; i < tam; i++)
    {
        char* bloque_logico = list_get(tag->bloques_logicos, i);
        char* hash = hash_file_md5(bloque_logico);

        // Obtenemos el número del bloque físico que estaba siendo usado.
        char* nro_bloque_fisico = config_aux_get_value_at(config_file, "BLOCKS", i);
        
        char* bloque_fisico_coincidente = config_get_string_value(hashes, hash);

        if (bloque_fisico_coincidente == NULL){ // No existe bloque físico con ese hash, se usa el actual.
        
            char* nombre_bloque_fisico = string_from_format("block%04d.dat", atoi(nro_bloque_fisico));
 
            config_set_value(hashes, hash, nombre_bloque_fisico);
            free(nombre_bloque_fisico);

        } else { // Existe bloque físico con ese hash, se hace deduplicación.
            int nro_bloque_fisico_viejo = atoi(nro_bloque_fisico);

            struct stat file_stat;
        
            if (stat(bloque_logico, &file_stat) == -1) {
                loggear_error(logger, "No se pudo obtener stat de %s", bloque_logico);
                // Aunque no se pudo hacer stat, intentamos desvincularlo de todas formas.
                return false;
            }

            unlink(bloque_logico);

            loggear_info(logger, "##QC %d - %s:%s Se eliminó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_name, tag_name, i , nro_bloque_fisico_viejo);
           
            // Si era el último link, liberar el bloque físico en el bitmap.
            if (file_stat.st_nlink == 1) {
                bitmap_mark_free(filesystem->bitmap, nro_bloque_fisico_viejo);
                loggear_info(logger, "##QC %d - Bloque Físico Liberado - Número de Bloque: %s", qc_id, nro_bloque_fisico_viejo);
            }
            
            // Creamos el nuevo hard link al bloque físico ya existente (deduplicación).
            char* path_fisico = string_from_format("%s/%s", filesystem->paths.pysical_blocks_path, bloque_fisico_coincidente);
            int resultado = link(path_fisico, bloque_logico);

            if (resultado !== 0){
                loggear_error(logger, "Fallo link");
                return false;
            }
            
            free(path_fisico);
            
            loggear_info(logger, "##QC %d - %s:%s Bloque Lógico %06d.dat se reasigna de block%04d.dat a %s", qc_id, file_name, tag_name, i, nro_bloque_fisico_viejo, bloque_fisico_coincidente);

            int nro_bloque = get_block_number_from_name(bloque_fisico_coincidente);
            config_aux_replace_value_at(config_file, "BLOCKS", i, string_itoa(nro_bloque));
        }

        free(hash);
    }
    
    config_set_value(config_file, "ESTADO", "COMMITED");

    config_save(config_file);
    config_save(hashes);
    config_destroy(config_file);
    config_destroy(hashes);
    free(path_config);

    pthread_mutex_unlock(&file->mutex);
    pthread_mutex_unlock(&filesystem->mutex_disco_fisico);
    
    return true;
}

bool delete_tag(int qc_id,fs_t* filesystem, char* file_name, char* tag_name){
    t_file* file = _fs_get_file(filesystem, file_name);

    if (file == NULL){
        loggear_error(logger, "El archivo %s no existe en el sistema.", file_name);
        return false;
    }

    t_tag* tag = _file_get_tag(file, tag_name);

    if (tag == NULL){
        loggear_error(logger, "La tag %s no existe en el archivo %s.", tag_name, file_name);
        return false;
    }

    pthread_mutex_lock(&file->mutex);
    t_tag* tag_eliminado = file_remove_tag(file, tag_name);
    pthread_mutex_unlock(&file->mutex);

    pthread_mutex_lock(&filesystem->mutex_disco_fisico);

    char* path_config = string_from_format("%s/%s/%s/metadata.config", filesystem->paths.files_path, file_name, tag_name);
    if (!path_config) return false;

    t_config* config_file = config_create(path_config);    

    int tam = list_size(tag_eliminado->bloques_logicos);
    for(int i = 0; i < tam; i++){
        char* nro_bloque_fisico = config_aux_get_value_at(config_file, "BLOCKS", i);
        char* bloque_logico = list_get(tag_eliminado->bloques_logicos, i);

        struct stat file_stat;

        if (stat(bloque_logico, &file_stat) == -1) {
            loggear_error(logger, "No se pudo obtener stat de %s", bloque_logico);
            pthread_mutex_unlock(&filesystem->mutex_disco_fisico);
            return false;
        }

        //Elimino el archivo lógico (hardlink físico)
        unlink(bloque_logico);

        loggear_info(logger, "##QC %d - %s:%s Se eliminó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_name, tag_name, i , atoi(nro_bloque_fisico));

        if (file_stat.st_nlink == 1) {
            bitmap_mark_free(filesystem->bitmap, atoi(nro_bloque_fisico));
            loggear_info(logger, "##QC %d - Bloque Físico Liberado - Número de Bloque: %s", qc_id, nro_bloque_fisico);
        }
    }

    list_destroy_and_destroy_elements(tag_eliminado->bloques_logicos, free);
        
    pthread_mutex_unlock(&filesystem->mutex_disco_fisico);

    unlink(tag_eliminado->metadata_config_path);

    char * tag_folder = string_from_format("%s/%s/%s", filesystem->paths.files_path, file_name, tag_name);    

    char* logical_blocks_folder = string_from_format("%s/logical_blocks", tag_folder);

    if (rmdir(logical_blocks_folder) == -1) {
        loggear_error(logger, "No se pudo eliminar carpeta logical_blocks de tag %s", tag_eliminado->name);
        false;
    }

    if (rmdir(tag_folder) == -1) {
        loggear_error(logger, "No se pudo eliminar carpeta de tag %s", tag_eliminado->name);
        false;
    }

    free(tag_eliminado);
    free(path_config);

    free(logical_blocks_folder);
    free(tag_folder);
    return true;
}

bool write_block(int qc_id, fs_t* filesystem, char* file_name, char* tag_name, int numero_bloque_logico, char* data){
    t_file* file = _fs_get_file(filesystem, file_name);

    if (file == NULL){
        loggear_error(logger, "El archivo %s no existe en el sistema.", file_name);
        return false;
    }

    pthread_mutex_lock(&file->mutex);

    t_tag* tag = _file_get_tag(file, tag_name);

    if (tag == NULL){
        loggear_error(logger, "La tag %s no existe en el archivo %s.", tag_name, file_name);
        pthread_mutex_unlock(&file->mutex);
        return false;
    }

    t_config* config_file = config_create(tag->metadata_config_path);

    if (strcmp(config_get_string_value(config_file, "ESTADO"), "COMMITED") == 0){
        loggear_error(logger, "## WRITE NO PERMITIDO %s:%s se encuentra COMMITED", file_name, tag_name);
        pthread_mutex_unlock(&file->mutex);
        return false;
    }

    char* bloque_logico_path = list_get(tag->bloques_logicos, numero_bloque_logico);

    struct stat stat_file;
    stat(bloque_logico_path, &stat_file);
    if (stat_file.st_nlink > 2){
        pthread_mutex_lock(&filesystem->mutex_disco_fisico);
        int nro_bloque_fisico = bitmap_get_free_block(filesystem->bitmap);
        pthread_mutex_unlock(&filesystem->mutex_disco_fisico);

        loggear_info(logger, "##QC %d - Bloque Físico Reservado - Número de Bloque: %d", qc_id, nro_bloque_fisico);

        //Actualizamos el metadata.config con el nuevo bloque físico
        t_config* config_file = config_create(tag->metadata_config_path);
        int bloque_fisico_viejo = atoi( config_aux_get_value_at( config_file, "BLOCKS", numero_bloque_logico) );
        config_aux_replace_value_at(config_file, "BLOCKS", numero_bloque_logico, string_itoa(nro_bloque_fisico));
        config_save(config_file);
        config_destroy(config_file);

        //Reapuntamos al bloque físico nuevo
        unlink(bloque_logico_path);

        loggear_info(logger, "##QC %d - %s:%s Se eliminó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_name, tag_name, numero_bloque_logico , bloque_fisico_viejo);

        int resultado = link(obtener_ruta_archivo_fisico(filesystem, nro_bloque_fisico), bloque_logico_path);

        if (resultado !== 0){
            loggear_error(logger, "Fallo link");
            return false;
        }

        loggear_info(logger, "##QC %d - %s:%s Se agregó el hard link del bloque lógico %06d.dat al bloque físico block%04d.dat", qc_id, file_name, tag_name, numero_bloque_logico , nro_bloque_fisico);
    }

    FILE* bloque_logico_file = fopen(bloque_logico_path, "wb");
    if (!bloque_logico_file)
    {
        loggear_error(logger, "No se pudo abrir el bloque lógico %s para escritura.", bloque_logico_path);
        pthread_mutex_unlock(&file->mutex);
        return false;
    }


    size_t written_bytes = fwrite(data, 1, filesystem->block_size, bloque_logico_file);
    if (written_bytes != filesystem->block_size){
        loggear_error(logger, "Error al escribir en el bloque lógico %s.", bloque_logico_path);
        fclose(bloque_logico_file);
        pthread_mutex_unlock(&file->mutex);
        return false;
    }

    fclose(bloque_logico_file);
    pthread_mutex_unlock(&file->mutex);

    return true;
}

char* read_block(int qc_id, fs_t* filesystem, char* file_name, char* tag_name, int numero_bloque_logico){
    t_file* file = _fs_get_file(filesystem, file_name);

    if (file == NULL){
        loggear_error(logger, "El archivo %s no existe en el sistema.", file_name);
        return NULL;
    }

    pthread_mutex_lock(&file->mutex);
    t_tag* tag = _file_get_tag(file, tag_name);

    if (tag == NULL){
        pthread_mutex_unlock(&file->mutex);
        loggear_error(logger, "La tag %s no existe en el archivo %s.", tag_name, file_name);
        return NULL;
    }

    if (list_size(tag->bloques_logicos) <= numero_bloque_logico)
    {
        pthread_mutex_unlock(&file->mutex);
        loggear_error(logger, "El bloque lógico %d no existe en %s:%s.", numero_bloque_logico, file_name, tag_name);
        return NULL;
    }
    
    char* path_bloque_logico = list_get(tag->bloques_logicos, numero_bloque_logico);

    //Obtengo bloque físico, como los bloques lógicos son hardlinks al físico: 

    

    FILE *f = fopen(path_bloque_logico, "rb");
    if (!f) {
        pthread_mutex_unlock(&file->mutex);
        loggear_error(logger, "No se pudo abrir archivo %s:%s", file_name, tag_name);
        return NULL;
    }

    // Ir al final para saber el tamaño
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);  // volver a inicio

    // Reservar buffer para todo el archivo (+1 si quieres terminarlo en '\0')
    char *buffer = malloc(size + 1);
    if (!buffer) {
        pthread_mutex_unlock(&file->mutex);
        loggear_error(logger, "No hay memoria para leer archivo %s:%s", file_name, tag_name);
        fclose(f);
        return NULL;
    }
    
    // Leer todo
    size_t read_bytes = fread(buffer, 1, size, f);

    buffer[read_bytes] = '\0';

    // Cerrar archivo
    fclose(f);

    pthread_mutex_unlock(&file->mutex);
    

    return buffer;
}

