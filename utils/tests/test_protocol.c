/*
 * Tests para utils/protocol.h
 *
 * Cubren el contrato de proto_payload_if_prefixed:
 *  - Matchea sólo si el mensaje comienza EXACTAMENTE con el prefijo indicado.
 *  - Devuelve un puntero (const) al payload inmediatamente después del prefijo.
 *  - No realiza copias (aliasing esperado sobre el buffer de entrada).
 *  - No tolera espacios inmediatamente después del prefijo/‘:’ (decisión explícita de contrato).
 *  - Case-sensitive: los prefijos deben coincidir en mayúsculas/minúsculas.
 */

#include <assert.h>
#include <string.h>
#include <stdio.h>

#include <utils/protocol.h>

/* Caso feliz: prefijo correcto + payload.
 * Verifica también aliasing (el puntero apunta dentro de la cadena original).
 */
static void test_payload_on_match_and_aliasing() {
    const char* s = "READ:123:abc";
    const char* p = proto_payload_if_prefixed(s, PROTO_READ);
    assert(p != NULL);
    assert(strcmp(p, "123:abc") == 0);
    assert(p == s + strlen(PROTO_READ));
}

/* Robustez ante NULL: cualquiera de los parámetros en NULL no matchea. */
static void test_null_inputs() {
    assert(proto_payload_if_prefixed(NULL, PROTO_READ) == NULL);
    assert(proto_payload_if_prefixed("READ:1", NULL) == NULL);
}

/* No debe matchear cuando el prefijo no coincide exactamente (parcial/extendido/embebido). */
static void test_no_match_variants() {
    assert(proto_payload_if_prefixed("WRONG", PROTO_READ) == NULL);
    // prefijo parcial, extendido o embebido
    assert(proto_payload_if_prefixed("REA:1",   PROTO_READ) == NULL);
    assert(proto_payload_if_prefixed("READX:1", PROTO_READ) == NULL);
    assert(proto_payload_if_prefixed("XREAD:1", PROTO_READ) == NULL);
}

/* Debe existir ':' inmediatamente tras el prefijo para considerar que hay payload. */
static void test_missing_colon_after_prefix() {
    assert(proto_payload_if_prefixed("READ", PROTO_READ) == NULL);
    assert(proto_payload_if_prefixed("PATH_QUERY", PROTO_PATH_QUERY) == NULL);
}

/* El payload puede ser vacío (cadena termina tras ':'). */
static void test_empty_payload() {
    const char* p = proto_payload_if_prefixed("PATH_QUERY:", PROTO_PATH_QUERY);
    assert(p != NULL);
    assert(*p == '\0');
}

/* Los ':' dentro del payload son válidos y se entregan tal cual. */
static void test_multiple_colons_in_payload() {
    const char* p = proto_payload_if_prefixed("READ:a:b:c", PROTO_READ);
    assert(p != NULL);
    assert(strcmp(p, "a:b:c") == 0);
}

/* El contrato es case-sensitive: 'read' no equivale a 'READ'. */
static void test_case_sensitivity() {
    assert(proto_payload_if_prefixed("read:1", PROTO_READ) == NULL);
}

/* No se toleran espacios alrededor del separador por simplicidad del protocolo. */
static void test_spaces_not_allowed() {
    // espacio antes de ':' rompe el prefijo
    assert(proto_payload_if_prefixed("READ :1", PROTO_READ) == NULL);
    // espacio inmediatamente después de ':' no permitido por contrato
    assert(proto_payload_if_prefixed("READ: 1", PROTO_READ) == NULL);
}

int main(void) {
    test_payload_on_match_and_aliasing();
    test_null_inputs();
    test_no_match_variants();
    test_missing_colon_after_prefix();
    test_empty_payload();
    test_multiple_colons_in_payload();
    test_case_sensitivity();
    test_spaces_not_allowed();
    printf("All protocol tests passed.\n");
    return 0;
}
