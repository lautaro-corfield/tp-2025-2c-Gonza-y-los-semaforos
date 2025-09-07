#include "worker_manager.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <utils/protocol.h>
#include <utils/comunication/comunication.h>

void atender_worker_manager(master_t* master, int fd, const char* worker_id) {
    if (!master) return;
    
    worker_t* worker = malloc(sizeof(worker_t));
    worker->fd = fd;
    snprintf(worker->id, sizeof(worker->id), "%s", worker_id ? worker_id : "0");
    worker->busy = false;
    worker->current_qid = -1;
    
    master_register_worker(master, worker);
    
    qc_t* qc = master_get_next_pending_qc(master);
    if (qc) {
        master_assign_query_to_worker(master, worker, qc);
        
        char buffer_msg[1200];
        snprintf(buffer_msg, sizeof(buffer_msg), PROTO_QUERY_ID "%d", qc->query_id);
        enviar_mensaje(buffer_msg, worker->fd);
        
        snprintf(buffer_msg, sizeof(buffer_msg), PROTO_PATH_QUERY "%s", qc->path);
        enviar_mensaje(buffer_msg, worker->fd);
    }
    
    while (1) {
        char* msg = recibir_mensaje(fd);
        if (!msg) break;
        
        if (strncmp(msg, PROTO_READ, 5) == 0) {
            char* p = msg + 5;
            int qid = atoi(p);
            char* sep1 = strchr(p, ':');
            if (sep1) {
                const char* rest = sep1 + 1;
                qc_t* dest = master_find_qc_by_id(master, qid);
                if (dest) {
                    char out[1200];
                    snprintf(out, sizeof(out), PROTO_QC_READ "%s", rest);
                    enviar_mensaje(out, dest->fd);
                    log_info(master->logger, "## Se envía un mensaje de lectura de la Query %d en el Worker %s al Query Control", 
                             qid, worker->id);
                }
            }
        } else if (strncmp(msg, PROTO_FIN, 4) == 0) {
            char* p = msg + 4;
            int qid = atoi(p);
            char* sep = strchr(p, ':');
            const char* motivo = sep ? sep + 1 : "OK";
            
            qc_t* dest = master_find_qc_by_id(master, qid);
            if (dest) {
                char out[256];
                snprintf(out, sizeof(out), PROTO_QC_FIN "%s", motivo);
                enviar_mensaje(out, dest->fd);
            }
            
            master_worker_finished_query(master, worker);
            
            qc_t* next = master_get_next_pending_qc(master);
            if (next) {
                master_assign_query_to_worker(master, worker, next);
                
                char buffer_msg[1200];
                snprintf(buffer_msg, sizeof(buffer_msg), PROTO_QUERY_ID "%d", next->query_id);
                enviar_mensaje(buffer_msg, worker->fd);
                
                snprintf(buffer_msg, sizeof(buffer_msg), PROTO_PATH_QUERY "%s", next->path);
                enviar_mensaje(buffer_msg, worker->fd);
            }
        }
        free(msg);
    }
    
    if (worker->current_qid >= 0) {
        qc_t* dest = master_find_qc_by_id(master, worker->current_qid);
        if (dest) {
            char out[256];
            snprintf(out, sizeof(out), PROTO_QC_FIN "%s", "WORKER_DOWN");
            enviar_mensaje(out, dest->fd);
        }
    }
    
    master_unregister_worker(master, fd);
    liberar_conexion(fd);
}