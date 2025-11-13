#include "main.h"
#include <errno.h>
#include <limits.h>
#include <unistd.h>

static char* build_mount_point(const char* relative_path);
static bool starts_with(const char* text, const char* prefix);

paths_t paths;

int fs_size;
int block_size;
int num_blocks;

t_logger * logger;
t_config * config;
int server_fd;

int main(int argc, char* argv[]) {

    if (!inicializar(argc, argv)) {
        liberar_recursos();
        abort();
    }

    /**
     * Se debe inicializar el FS aquí
     */
    const char* fresh_start = config_get_string_value(config, "FRESH_START");

    if(!fs_init(paths.mount_point,fresh_start)){
        liberar_recursos();
        abort();
    }
    

    char* puerto_escucha = config_get_string_value(config, KEY_PUERTO_ESCUCHA);

    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        loggear_error(logger, "No se pudo iniciar Storage en puerto %s", puerto_escucha);
        liberar_recursos();
        abort();
    }

    server_fd = server_fd;

    loggear_info(logger, "Storage escuchando en puerto %s", puerto_escucha);

    while (true){
        int* cliente_fd = malloc(sizeof(int)); 
        *cliente_fd = esperar_cliente(server_fd);
        
        if (*cliente_fd < 0) {
            loggear_error(logger, "Fallo al aceptar cliente");
            continue;
        }
        
        t_nuevo_cliente* cliente = esperar_handshake(*cliente_fd);

        // Enviamos hansdhake OK al Worker
        confirm_handshake_worker(*cliente_fd);
        
        if (cliente == NULL) {
            loggear_error(logger, "Fallo al recibir paquete");
            liberar_conexion(*cliente_fd);
            free(cliente_fd);
            continue;
        }

        if (cliente->modulo != MODULO_WORKER) {
            loggear_error(logger, "Cliente no es WORKER");
            eliminar_nuevo_cliente(cliente);
            liberar_conexion(*cliente_fd);
            free(cliente_fd);
            continue;
        }

        
        worker_args_t* args = malloc(sizeof(worker_args_t));
        args->worker_fd = *cliente_fd;
        args->cliente = cliente;
        args->config = config;
        args->logger = logger;

        free(cliente_fd);
        pthread_t thread;
        pthread_create(&thread, NULL, worker_handler, args);
        pthread_detach(thread);
    }
    
    liberar_recursos();

    return 0;
}

bool inicializar(int argc, char* argv[]) {

    if (argc != 2){
        fprintf(stderr, "Hay un error en los parametros pasados\n");
        return false;
    }

    config = config_create(argv[1]);
    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");

    if (!config) {
        fprintf(stderr, "No se pudo abrir src/.config del storage\n");
        return false;
    }

    logger = logger_create("storage.log", "STORAGE", true, log_level_from_string(log_level_str));
    
    if (!logger){
        // No se puede usar el logger, así que imprimimos a stderr
        fprintf(stderr, "Error al crear el logger.\n");
        return false;
    }
    
    char* relative_path = config_get_string_value(config, "PUNTO_MONTAJE");
    paths.mount_point = build_mount_point(relative_path);
    if (paths.mount_point == NULL) {
        loggear_error(logger, "No se pudo determinar el punto de montaje absoluto");
        return false;
    }

    paths.superblock_path = string_from_format("%s/superblock.config", paths.mount_point);
    paths.files_path = string_from_format("%s/files", paths.mount_point);
    paths.pysical_blocks_path = string_from_format("%s/physical_blocks", paths.mount_point);
    paths.bitmap_path = string_from_format("%s/bitmap.bin", paths.mount_point);
    paths.blocks_hash_index_path = string_from_format("%s/blocks_hash_index.config", paths.mount_point);    

    loggear_info(logger, "Mount path. %s", paths.mount_point);
    loggear_info(logger, "Superblock path. %s", paths.superblock_path);
    // server_fd = -1;
    // pthread_mutex_init(&mutex_archivos, NULL);

    return true;
}

void confirm_handshake_worker(int worker_fd){
    t_buffer* buffer = buffer_create(0);
    t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
    send_package(worker_fd, paquete_handshake_ok);
    destroy_package(paquete_handshake_ok);
}

void liberar_recursos() {
    liberar_conexion(server_fd);
    if (config) config_destroy(config);
    if (logger) logger_destroy(logger);
}

static char* build_mount_point(const char* relative_path) {
    if (relative_path == NULL) {
        return NULL;
    }

    if (starts_with(relative_path, "/")) {
        return strdup(relative_path);
    }

    const char* normalized_relative = relative_path;
    while (starts_with(normalized_relative, "./")) {
        normalized_relative += 2;
        while (normalized_relative[0] == '/') {
            normalized_relative++;
        }
    }

    if (strcmp(normalized_relative, ".") == 0) {
        normalized_relative = "";
    }

    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        loggear_error(logger, "No se pudo obtener el cwd: %s", strerror(errno));
        return NULL;
    }

    if (normalized_relative[0] == '\0') {
        return strdup(cwd);
    }

    if (string_ends_with(cwd, "/")) {
        return string_from_format("%s%s", cwd, normalized_relative);
    }

    return string_from_format("%s/%s", cwd, normalized_relative);
}

static bool starts_with(const char* text, const char* prefix) {
    if (text == NULL || prefix == NULL) {
        return false;
    }

    size_t prefix_len = strlen(prefix);
    size_t text_len = strlen(text);

    if (prefix_len > text_len) {
        return false;
    }

    return strncmp(text, prefix, prefix_len) == 0;
}
