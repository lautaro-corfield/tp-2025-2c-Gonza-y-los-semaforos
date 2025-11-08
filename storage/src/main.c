#include "main.h"


int main(int argc, char* argv[]) {
    storage_resources_t resources = {0};

    if (!inicializar(&resources, argc, argv)) {
        liberar_recursos(&resources);
        abort();
    }

    /**
     * Se debe inicializar el FS aquí
     */
    const char* punto_montaje = config_get_string_value(resources.config, "PUNTO_MONTAJE");
    const char* fresh_start = config_get_string_value(resources.config, "FRESH_START");
    if(fs_init(punto_montaje, fresh_start)){
        liberar_recursos(&resources);
        abort();
    }
    

    char* puerto_escucha = config_get_string_value(resources.config, KEY_PUERTO_ESCUCHA);

    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        loggear_error(resources.logger, "No se pudo iniciar Storage en puerto %s", puerto_escucha);
        liberar_recursos(&resources);
        abort();
    }

    resources.server_fd = server_fd;

    loggear_info(resources.logger, "Storage escuchando en puerto %s", puerto_escucha);

    while (true){
        int* cliente_fd = malloc(sizeof(int)); 
        *cliente_fd = esperar_cliente(server_fd);
        
        if (*cliente_fd < 0) {
            loggear_error(resources.logger, "Fallo al aceptar cliente");
            continue;
        }
        
        t_nuevo_cliente* cliente = esperar_handshake(*cliente_fd);

        // Enviamos hansdhake OK al Worker
        confirm_handshake_worker(*cliente_fd);
        
        if (cliente == NULL) {
            loggear_error(resources.logger, "Fallo al recibir paquete");
            liberar_conexion(*cliente_fd);
            free(cliente_fd);
            continue;
        }

        if (cliente->modulo != MODULO_WORKER) {
            loggear_error(resources.logger, "Cliente no es WORKER");
            eliminar_nuevo_cliente(cliente);
            liberar_conexion(*cliente_fd);
            free(cliente_fd);
            continue;
        }

        
        worker_args_t* args = malloc(sizeof(worker_args_t));
        args->worker_fd = *cliente_fd;
        args->cliente = cliente;
        args->config = resources.config;
        args->logger = resources.logger;

        free(cliente_fd);
        pthread_t thread;
        pthread_create(&thread, NULL, worker_handler, args);
        pthread_detach(thread);
    }
    
    liberar_recursos(&resources);

    return 0;
}

bool inicializar(storage_resources_t* res, int argc, char* argv[]) {
    res->logger = logger_create("storage.log", "STORAGE", true, LOG_LEVEL_INFO);
    res->config = config_create(argv[1]);
    
    if (!res->logger){
        // No se puede usar el logger, así que imprimimos a stderr
        fprintf(stderr, "Error al crear el logger.\n");
        return false;
    }
    if (argc != 2){
        loggear_error(res->logger, "Hay un error en los parametros pasados");
        return false;
    }

    res->server_fd = -1;
    pthread_mutex_init(&res->mutex_archivos, NULL);

    if (!res->config) {
        loggear_error(res->logger, "No se pudo abrir src/.config del storage");
        return false;
    }
    return true;
}

void confirm_handshake_worker(int worker_fd){
    t_buffer* buffer = buffer_create(0);
    t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
    send_package(worker_fd, paquete_handshake_ok);
    destroy_package(paquete_handshake_ok);
}

void liberar_recursos(storage_resources_t* res) {
    liberar_conexion(res->server_fd);
    if (res->config) config_destroy(res->config);
    if (res->logger) logger_destroy(res->logger);
}