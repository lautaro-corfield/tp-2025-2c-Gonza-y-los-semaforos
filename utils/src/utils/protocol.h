#ifndef UTILS_PROTOCOL_H_
#define UTILS_PROTOCOL_H_

#include <stdbool.h>

// Handshakes
#define PROTO_HANDSHAKE_QC "HANDSHAKE_QC"
#define PROTO_HANDSHAKE_WORKER "HANDSHAKE_WORKER"
#define PROTO_HANDSHAKE_OK "HANDSHAKE_OK"

// Mensajes Master <-> QC / Worker
#define PROTO_PATH_QUERY "PATH_QUERY:"
#define PROTO_PRIORIDAD "PRIORIDAD:"
#define PROTO_QUERY_ID "QUERY_ID:"

// Worker -> Master
#define PROTO_READ "READ:"
#define PROTO_FIN "FIN:"

// Master -> QC
#define PROTO_QC_READ "QC_READ:"
#define PROTO_QC_FIN "QC_FIN:"

// Worker <-> Storage (mock CP1)
#define PROTO_GET_BLOCK_SIZE "GET_BLOCK_SIZE"
#define PROTO_BLOCK_SIZE "BLOCK_SIZE:"

// Helpers
// Devuelve puntero al payload si msg comienza con prefix, o NULL.
const char* proto_payload_if_prefixed(const char* msg, const char* prefix);

#endif // UTILS_PROTOCOL_H_

