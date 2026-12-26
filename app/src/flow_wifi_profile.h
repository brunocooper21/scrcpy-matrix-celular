/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
#ifndef SC_FLOW_WIFI_PROFILE_H
#define SC_FLOW_WIFI_PROFILE_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static inline bool
sc_matrix_serial_valid(const char *s) {
    if (!s) return false;
    size_t n = strlen(s);
    if (!n || n > 64) return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char) s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}
/* The wizard may target only a conventional private IPv4 WLAN address. */
static inline bool
sc_matrix_private_ipv4(const char *s) {
    if (!s || !*s || strlen(s) > 15) return false;
    unsigned octets[4] = {0};
    for (unsigned i = 0; i < 4; ++i) {
        unsigned count = 0, value = 0;
        const char *begin = s;
        while (*s >= '0' && *s <= '9') {
            if (++count > 3) return false;
            value = value * 10 + (unsigned)(*s++ - '0');
            if (value > 255) return false;
        }
        if (!count || (count > 1 && *begin == '0')) return false;
        octets[i] = value;
        if (i < 3) {
            if (*s++ != '.') return false;
        } else if (*s) return false;
    }
    /* Reject the conventional host-zero and broadcast endings. */
    if (octets[3] == 0 || octets[3] == 255) return false;
    return octets[0] == 10 ||
           (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31) ||
           (octets[0] == 192 && octets[1] == 168);
}
static inline bool
sc_matrix_setup_confirmed(const char *s) {
    return s && (!strcmp(s, "s\n") || !strcmp(s, "S\n") ||
                 !strcmp(s, "s\r\n") || !strcmp(s, "S\r\n"));
}
static inline bool
sc_matrix_profile_valid(const char *serial, const char *ip) {
    return sc_matrix_serial_valid(serial) && sc_matrix_private_ipv4(ip);
}
#endif
