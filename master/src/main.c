#include <utils/hello.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/comunication/comunication.h>
#include <commons/log.h>
#include <string.h>

static void finalizar();

int main(int argc, char* argv[]) {
    // Cargar configuración
    t_config* config = iniciar_config("src/.config");
    if (!config) {
        fprintf(stderr, "No se pudo abrir src/.config del Master\n");
        return 1;
    }

    char* puerto_escucha = obtener_valor_string_config(config, "PUERTO_ESCUCHA");

    t_log* logger = iniciar_logger("master.log", "MASTER", true, LOG_LEVEL_INFO);

    saludar("master");

    // Iniciar servidor
    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        log_error(logger, "No se pudo iniciar el servidor en puerto %s", puerto_escucha);
        config_destroy(config);
        return 2;
    }
    log_info(logger, "Master escuchando en puerto %s", puerto_escucha);

    // Aceptar un cliente (Query Control) y handshake simple
    int cliente_fd = esperar_cliente(server_fd);
    if (cliente_fd < 0) {
        log_error(logger, "Fallo al aceptar cliente");
        config_destroy(config);
        return 3;
    }

    char* msg = recibir_mensaje(cliente_fd);
    if (msg) {
        log_info(logger, "Recibido handshake: %s", msg);
        enviar_mensaje("HANDSHAKE_OK", cliente_fd);
        free(msg);
    } else {
        log_warning(logger, "No se recibió un handshake válido");
    }

    liberar_conexion(cliente_fd);
    liberar_conexion(server_fd);

    config_destroy(config);
    finalizar();

    return 0;
}

static void finalizar(){
}
