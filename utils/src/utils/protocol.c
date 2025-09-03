#include <utils/protocol.h>
#include <string.h>

const char* proto_payload_if_prefixed(const char* msg, const char* prefix) {
    if (!msg || !prefix) return NULL;
    size_t n = strlen(prefix);
    if (strncmp(msg, prefix, n) != 0) return NULL;
    return msg + n;
}

