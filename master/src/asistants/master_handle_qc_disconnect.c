
#include "master_handle_qc_disconnect.h"


void master_handle_qc_disconnect(qc_t* qc) {
    pthread_mutex_lock(&master->mutex_lista_queries);

    if (qc->estado == EXEC && qc->worker_asignado != NULL) {
        worker_t* worker = qc->worker_asignado;

        /* Marcá que hay una interrupción pendiente; la rutina que atiende
           al worker será la que envíe el mensaje por fd_interruptor y
           capture el PC/ack. */
        qc->estado = INTERRUPTED;
        worker->qc_asignado = qc;  // se mantiene la referencia informativa
        // acá podrías encolar una solicitud de interrupción o señal
    } else if (qc->estado == READY) {
        remove_qc_from_list(master->ready, qc);
        qc->estado = EXIT;
        list_add(master->exit, qc);
    }

    pthread_mutex_unlock(&master->mutex_lista_queries);

    if (qc->estado == INTERRUPTED) {
        master_request_worker_interrupt(worker, "DESCONEXION QC"); // helper que hace el send()
    } else {
        // sin worker asignado, basta con finalizar
        exit_query(qc->id);
    }
}