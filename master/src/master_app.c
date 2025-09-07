#include "master_app.h"
#include <stdlib.h>
#include <pthread.h>
#include <utils/hello.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/keys.h>

typedef struct {
    connection_manager_t* conn_manager;
    int client_fd;
} connection_thread_args_t;

static void* handle_connection_thread(void* arg) {
    connection_thread_args_t* args = (connection_thread_args_t*)arg;
    connection_manager_handle_connection(args->conn_manager, args->client_fd);
    free(args);
    return NULL;
}

master_app_t* master_app_create(void) {
    master_app_t* app = malloc(sizeof(master_app_t));
    if (!app) return NULL;
    
    app->server = NULL;
    app->workers = NULL;
    app->qcs = NULL;
    app->conn_manager = NULL;
    app->router = NULL;
    app->config = NULL;
    app->logger = NULL;
    app->running = false;
    
    return app;
}

void master_app_destroy(master_app_t* app) {
    if (!app) return;
    
    if (app->running) {
        master_app_stop(app);
    }
    
    connection_manager_destroy(app->conn_manager);
    message_router_destroy(app->router);
    master_server_destroy(app->server);
    worker_registry_destroy(app->workers);
    qc_registry_destroy(app->qcs);
    
    if (app->config) {
        config_destroy(app->config);
    }
    if (app->logger) {
        log_destroy(app->logger);
    }
    
    free(app);
}

bool master_app_initialize(master_app_t* app) {
    if (!app) return false;
    
    app->config = iniciar_config("src/.config");
    if (!app->config) {
        fprintf(stderr, "No se pudo abrir src/.config del Master\n");
        return false;
    }
    
    app->logger = iniciar_logger("master.log", "MASTER", true, LOG_LEVEL_INFO);
    if (!app->logger) {
        config_destroy(app->config);
        return false;
    }
    
    saludar("master");
    
    app->workers = worker_registry_create();
    app->qcs = qc_registry_create();
    if (!app->workers || !app->qcs) {
        return false;
    }
    
    char* puerto_escucha = obtener_valor_string_config(app->config, KEY_PUERTO_ESCUCHA);
    app->server = master_server_create(puerto_escucha, app->logger);
    if (!app->server) {
        return false;
    }
    
    app->router = message_router_create(app->workers, app->qcs, app->logger);
    if (!app->router) {
        return false;
    }
    
    app->conn_manager = connection_manager_create(app->server, app->workers, app->qcs, app->router, app->logger);
    if (!app->conn_manager) {
        return false;
    }
    
    if (!master_server_start(app->server, app->logger)) {
        return false;
    }
    
    app->running = true;
    return true;
}

void master_app_run(master_app_t* app) {
    if (!app || !app->running) return;
    
    while (app->running) {
        int client_fd = master_server_accept_client(app->server);
        if (client_fd < 0) continue;
        
        connection_thread_args_t* args = malloc(sizeof(connection_thread_args_t));
        args->conn_manager = app->conn_manager;
        args->client_fd = client_fd;
        
        pthread_t thread;
        pthread_create(&thread, NULL, handle_connection_thread, args);
        pthread_detach(thread);
    }
}

void master_app_stop(master_app_t* app) {
    if (!app) return;
    
    app->running = false;
    master_server_stop(app->server);
}