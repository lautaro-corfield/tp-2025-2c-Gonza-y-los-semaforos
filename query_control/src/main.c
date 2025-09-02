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
        fprintf(stderr, "No se pudo abrir src/.config\n");
        return 1;
    }

    char* ip_master = obtener_valor_string_config(config, "IP_MASTER");
    char* puerto_master = obtener_valor_string_config(config, "PUERTO_MASTER");

    t_log* logger = iniciar_logger("query_control.log", "QUERY_CONTROL", true, LOG_LEVEL_INFO);

    saludar("query_control");

    // Conectar al Master
    int socket_master = crear_conexion(ip_master, puerto_master);
    if (socket_master < 0) {
        log_error(logger, "Fallo la conexión al Master (%s:%s)", ip_master, puerto_master);
        config_destroy(config);
        return 2;
    }

    // Handshake simple
    enviar_mensaje("HANDSHAKE_QC", socket_master);
    char* respuesta = recibir_mensaje(socket_master);
    if (respuesta && strcmp(respuesta, "HANDSHAKE_OK") == 0) {
        log_info(logger, "## Conexión al Master exitosa. IP: %s, Puerto: %s", ip_master, puerto_master);
    } else {
        log_error(logger, "Handshake con Master fallido");
    }

    free(respuesta);
    liberar_conexion(socket_master);

    config_destroy(config);
    finalizar();
    return 0;
}

static void finalizar(){
}
