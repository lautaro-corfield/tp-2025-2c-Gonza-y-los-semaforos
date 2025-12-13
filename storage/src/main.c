#include "main.h"
#include <errno.h>
#include <limits.h>
#include <unistd.h>

static char* build_mount_point(const char* relative_path);
static bool starts_with(const char* text, const char* prefix);

fs_t* filesystem;

int cantidad_workers;
pthread_mutex_t mutex_workers;

t_logger * logger;
t_config * config;
int server_fd;


int main(int argc, char* argv[]) {

    if (!inicializar(argc, argv)) {
        liberar_recursos();
        abort();
    }

    char* relative_path = config_get_string_value(config, "PUNTO_MONTAJE");
    char* mount_path = build_mount_point(relative_path);
    if (mount_path == NULL) {
        loggear_error(logger, "No se pudo determinar el punto de montaje absoluto");
        return false;
    }

    /**
     * Se debe inicializar el FS aquí
     */
    const char* fresh_start_val = config_get_string_value(config, "FRESH_START");
    bool fresh_start = (strcmp(fresh_start_val, "TRUE") == 0);

    filesystem = fs_init(mount_path,fresh_start);

    if(filesystem == NULL){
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
        confirm_handshake_worker(*cliente_fd, filesystem->block_size);
        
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

        free(cliente_fd);
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_t thread;
        pthread_create(&thread, &attr, worker_handler, args);
        pthread_attr_destroy(&attr);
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
    
    cantidad_workers = 0;
    pthread_mutex_init(&mutex_workers, NULL);

    return true;
}

void confirm_handshake_worker(int worker_fd, int tam_bloque){
    t_buffer* buffer = buffer_create(0);
    t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
    buffer_add_int32(buffer, tam_bloque);
    send_package(worker_fd, paquete_handshake_ok);
    destroy_package(paquete_handshake_ok);
}

void liberar_recursos() {
    liberar_conexion(server_fd);
    if (config) config_destroy(config);
    if (logger) logger_destroy(logger);
    pthread_mutex_destroy(&mutex_workers);
    fs_destroy(filesystem);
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
