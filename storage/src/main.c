#include <utils/hello.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <commons/log.h>
#include <string.h>



int main(int argc, char* argv[]) {
    t_log* logger = iniciar_logger("storage.log", "STORAGE", true, LOG_LEVEL_INFO);
    saludar("storage");

    t_config* config = iniciar_config("src/.config");
    if (!config) {
        fprintf(stderr, "No se pudo abrir src/.config de Storage\n");
        return 1;
    }

    char* puerto_escucha = obtener_valor_string_config(config, KEY_PUERTO_ESCUCHA);
    char* valor_tb = obtener_valor_string_config(config, KEY_TAMANIO_BLOQUE);
    int tamanio_bloque = valor_tb ? atoi(valor_tb) : 4096; // default

    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        log_error(logger, "No se pudo iniciar Storage en puerto %s", puerto_escucha);
        config_destroy(config);
        return 2;
    }
    log_info(logger, "Storage escuchando en puerto %s", puerto_escucha);

    int cliente_fd = esperar_cliente(server_fd);
    if (cliente_fd < 0) {
        log_error(logger, "Fallo al aceptar cliente");
        config_destroy(config);
        return 3;
    }

    char* msg = recibir_mensaje(cliente_fd);
    if (msg && strcmp(msg, PROTO_GET_BLOCK_SIZE) == 0) {
        char resp[64];
        snprintf(resp, sizeof(resp), PROTO_BLOCK_SIZE "%d", tamanio_bloque);
        enviar_mensaje(resp, cliente_fd);
        log_info(logger, "Atendida solicitud de tamaño de bloque: %d", tamanio_bloque);
    } else {
        log_warning(logger, "Solicitud desconocida: %s", msg ? msg : "(null)");
    }
    free(msg);

    liberar_conexion(cliente_fd);
    liberar_conexion(server_fd);
    config_destroy(config);

    
    return 0;
}

