
#include "qc_observer.h"


void * qc_observer(void * args){
    qc_t* qc = (qc_t*) args;

    char buffer[1];
    int bytes_received = recv(*(qc->fd), buffer, sizeof(buffer), 0);

    if (bytes_received <= 0){
        loggear_info(logger, "## Se desconectó el Query Control (fd: %d). Archivo: %s, Prioridad: %d", *(qc->fd), qc->path, qc->prioridad);
        
        //TODO
        exit_query(qc->id);

        loggear_info(logger,"## Se desaloja la Query %d (%d) del Worker %d - Motivo: DESCONEXION",qc->id,qc->prioridad,qc->worker_asignado->id);

    }

    return NULL;
}
