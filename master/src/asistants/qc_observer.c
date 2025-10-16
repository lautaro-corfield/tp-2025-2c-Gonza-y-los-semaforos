
#include "qc_observer.h"


void * qc_observer(void * args){
    qc_t* qc = (qc_t*) args;

    /* Bloquea hasta que el QC cierre el socket. Como el QC no envía datos,
       este hilo vive mientras la conexión esté abierta. */
    char dummy;
    int bytes_received = recv(*(qc->fd), &dummy, sizeof(dummy), 0);

    if (bytes_received <= 0){
        loggear_info(logger, "## Se desconectó el Query Control (fd: %d). Archivo: %s, Prioridad: %d", *(qc->fd), qc->path, qc->prioridad);

        master_handle_qc_disconnect(qc);

    }

    return NULL;
}
