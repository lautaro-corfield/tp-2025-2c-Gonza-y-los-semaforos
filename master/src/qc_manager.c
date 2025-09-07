#include "qc_manager.h"
#include <stdlib.h>
#include <string.h>
#include <utils/protocol.h>
#include <utils/comunication/comunication.h>

void atender_qc_manager(master_t* master, int fd) {
    if (!master) return;
    
    char* combined_msg = recibir_mensaje(fd);
    const char* path_query = NULL;
    const char* prioridad = NULL;
    
    if (combined_msg) {
        char* path_start = strstr(combined_msg, PROTO_PATH_QUERY);
        if (path_start) {
            path_start += strlen(PROTO_PATH_QUERY);
            char* prio_start = strstr(path_start, PROTO_PRIORIDAD);
            if (prio_start) {
                size_t path_len = prio_start - path_start;
                char* path_buffer = malloc(path_len + 1);
                strncpy(path_buffer, path_start, path_len);
                path_buffer[path_len] = '\0';
                path_query = path_buffer;
                
                prioridad = prio_start + strlen(PROTO_PRIORIDAD);
            }
        }
    }
    
    if (!path_query || !prioridad) {
        log_error(master->logger, "Mensaje inválido de QC: faltan PATH_QUERY o PRIORIDAD");
        free(combined_msg);
        liberar_conexion(fd);
        return;
    }
    
    int qid = master_register_qc(master, fd, path_query, prioridad);
    qc_t* qc = master_find_qc_by_id(master, qid);
    
    worker_t* worker = master_get_free_worker(master);
    if (worker && qc) {
        master_assign_query_to_worker(master, worker, qc);
        
        char buffer_msg[1200];
        snprintf(buffer_msg, sizeof(buffer_msg), PROTO_QUERY_ID "%d", qc->query_id);
        enviar_mensaje(buffer_msg, worker->fd);
        
        snprintf(buffer_msg, sizeof(buffer_msg), PROTO_PATH_QUERY "%s", qc->path);
        enviar_mensaje(buffer_msg, worker->fd);
    } else if (qc) {
        master_add_pending_qc(master, qc);
    }
    
    char* any = recibir_mensaje(fd);
    free(any);
    
    master_unregister_qc(master, fd);
    liberar_conexion(fd);
    
    if (path_query) {
        free((char*)path_query);
    }
    free(combined_msg);
}