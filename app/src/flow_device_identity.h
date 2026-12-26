/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
#ifndef SC_FLOW_DEVICE_IDENTITY_H
#define SC_FLOW_DEVICE_IDENTITY_H
#include <stdbool.h>

/* Local exact comparison, ASCII case-insensitive, with no default device. */
static inline unsigned char
sc_j5_identity_fold(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? (unsigned char) (c + ('a' - 'A')) : c;
}

static inline bool
sc_j5_identity_matches(const char *expected, const char *actual) {
    if (!expected || !*expected || !actual || !*actual) {
        return false;
    }
    while (*expected && *actual &&
           sc_j5_identity_fold((unsigned char) *expected) ==
           sc_j5_identity_fold((unsigned char) *actual)) {
        ++expected;
        ++actual;
    }
    return !*expected && !*actual;
}
#endif
