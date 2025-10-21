#include "qc_manager.h"

void* atender_qc(void* args) {
    
    qc_t* qc = (qc_t*) args;
    
    // Cramos un hilo para escuchar desconexion del QC
    pthread_t thread;
    pthread_create(&thread, NULL, qc_observer, qc);
    pthread_detach(thread);

    master_new_query(qc); // Entrada QC al Planificador

    // Enviamos el OK al QC
    t_buffer* buffer = buffer_create(0);
    t_package* paquete_handshake_ok = create_package(HANDSHAKE_OK, buffer);
    send_package(*(qc->fd), paquete_handshake_ok);
    destroy_package(paquete_handshake_ok);

    loggear_info(logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %d - Id asignado: %d. Nivel multiprocesamiento %d",qc->nombre_archivo, qc_get_prioridad(qc), qc->id, master_nivel_multiprogramacion());
    
    return NULL;
}
