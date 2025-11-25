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
    QUERY_RESULT,           // W -> M: Envía resultado parcial/final de la query
    WORKER_INTERRUPT,       // W -> M: Avisa que fue interrumpido
    WORKER_DISCONNECTED,    // W -> M: Worker se desconecta
    QUERY_FINISHED,          // w -> M: Worker avisa a Master que finalizo la query. (END)

    // Master <-> QC
    NEW_QUERY,              // QC -> M: Envía una nueva query
    QUERY_READ,             // M -> QC: Actualiza al QC sobre el estado de su query
    END_QUERY,              // M -> QC: Informa que la query ha finalizado

    // Worker <-> Storage
    INSTRUCTION_EXECUTED_CORRECTLY, // S -> W: El storage le avisa a W que se ejecuto la instrucción pedida correctamente.
    ERROR_EXECUTING_INSTRUCTION,   // S -> W: El storage le avisa a W que se hubo error al ejecutar ejecuto la instrucción pedida.
    READ_CORRECTLY,               // S -> W: El storage le avisa a W se hizo la lectura correctamente (le manda info al W).
    WRITE_CORRECTLY,              // S -> W: El storage le avisa a W se hizo la escritura correctamente (le manda info al W).

    // Errores
    OP_ERROR,

    REQUIRED_FRAMES, //W -> S: El Worker le solicita frames al storage. 
    REQUIRED_PAGE_REPLACEMENT //W -> S: El Worker le envia a storage los frames a reemplazar. 

} op_code;


// Helpers
// Devuelve puntero al payload si msg comienza con prefix, o NULL.
const char* proto_payload_if_prefixed(const char* msg, const char* prefix);

#endif // UTILS_PROTOCOL_H_

