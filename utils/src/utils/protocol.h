#ifndef UTILS_PROTOCOL_H_
#define UTILS_PROTOCOL_H_

#include <stdbool.h>

typedef enum {
    // Handshakes
    HANDSHAKE,
    HANDSHAKE_OK,
    AUTHENTICATION_ERROR,

    // Master <-> Worker
    QUERY_REQUEST,          // M -> W: Envía una nueva query para procesar
    WORKER_PREEMPT,         // M -> W: Ordena al Worker pausar la query actual
    PREEMPT_ACK,            // W -> M: Confirma que la query fue pausada
    PREEMPT_CONTEXT,        // W -> M: Envía contexto de ejecución durante preemption
    QUERY_RESULT,           // W -> M: Envía resultado parcial/final de la query
    WORKER_INTERRUPT,       // W -> M: Avisa que fue interrumpido
    WORKER_DISCONNECTED,    // W -> M: Worker se desconecta

    // Master <-> QC
    NEW_QUERY,              // QC -> M: Envía una nueva query
    QUERY_READ,             // M -> QC: Actualiza al QC sobre el estado de su query
    END_QUERY,              // M -> QC: Informa que la query ha finalizado
    
    // Errores
    OP_ERROR
} op_code;


// Helpers
// Devuelve puntero al payload si msg comienza con prefix, o NULL.
const char* proto_payload_if_prefixed(const char* msg, const char* prefix);

#endif // UTILS_PROTOCOL_H_

