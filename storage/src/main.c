
#include <string.h>
#include <pthread.h>

#include <commons/config.h>

#include <utils/logger.h>
#include <utils/comunication/comunication.h>
#include <utils/thread_args.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/logger.h>

#include "worker_handler.h"

int main(int argc, char* argv[]) {
    t_logger* logger = logger_create("storage.log", "STORAGE", true, LOG_LEVEL_INFO);

    if (argc != 2){
        loggear_error(logger, "Hay un error en los parametros pasados");
        return 1;
    }

    t_config* config = config_create(argv[1]);

    if (!config) {
        loggear_error(logger, "No se pudo abrir archivo config de Storage");
        return 1;
    }

    char* puerto_escucha = config_get_string_value(config, KEY_PUERTO_ESCUCHA);
    //char* valor_tb = config_get_string_value(config, KEY_TAMANIO_BLOQUE);
    //int tamanio_bloque = valor_tb ? atoi(valor_tb) : 4096; // default

    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        loggear_error(logger, "No se pudo iniciar Storage en puerto %s", puerto_escucha);
        config_destroy(config);
        return 2;
    }

    loggear_info(logger, "Storage escuchando en puerto %s", puerto_escucha);

    while (1)
    {
        int* cliente_fd = malloc(sizeof(int)); 
        *cliente_fd = esperar_cliente(server_fd);
        
        if (*cliente_fd < 0) {
            loggear_error(logger, "Fallo al aceptar cliente");
            continue;
        }
        
        t_nuevo_cliente* cliente = esperar_handshake(*cliente_fd);
        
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

        loggear_info(logger, "Conexion entrante de WORKER");
        thread_args_t* args = create_thread_args(cliente_fd, cliente);
        pthread_t thread;
        pthread_create(&thread, NULL, worker_handler, args);
        pthread_detach(thread);

    }
    
    liberar_conexion(server_fd);
    config_destroy(config);

    return 0;
}

