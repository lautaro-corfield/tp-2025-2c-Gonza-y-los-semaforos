
#include "qc_observer.h"
#include "master_handle_qc_disconnect.h"


void * qc_observer(void * args){
    qc_t* qc = (qc_t*) args;

    /* Bloquea hasta que el QC cierre el socket. Como el QC no envía datos,
       este hilo vive mientras la conexión esté abierta. */
    char dummy;
    int bytes_received = recv(*(qc->fd), &dummy, sizeof(dummy), 0);

    if (bytes_received <= 0){
        if (qc_get_estado(qc) == EXIT){
            return NULL;
        }
        
        loggear_info(logger, "## Se desconectó el Query Control (fd: %d). Archivo: %s, Prioridad: %d", *(qc->fd), qc->nombre_archivo, qc_get_prioridad(qc));

        master_qc_disconnected(qc);
    } else {
        loggear_warning(logger, "## Se leyo contenido del Query Control (fd: %d). Archivo: %s, Contenido: %c", *(qc->fd), qc->nombre_archivo,dummy);
    }

    return NULL;
}
