/* Pure local unit tests, no ADB, no device. */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include "../app/src/flow_device_identity.h"
int main(void) {
    assert(sc_j5_identity_matches("TEST-ABC-1", "test-abc-1"));
    assert(sc_j5_identity_matches("TEST-ABC-1", "TEST-ABC-1"));
    assert(!sc_j5_identity_matches("TEST-ABC-1", "TEST-ABC-2"));
    assert(!sc_j5_identity_matches("TEST-ABC-1", "TEST-ABC-1x"));
    assert(!sc_j5_identity_matches("TEST-ABC-1", "TEST-ABC"));
    assert(!sc_j5_identity_matches("", "TEST-ABC-1"));
    assert(!sc_j5_identity_matches(NULL, "TEST-ABC-1"));
    assert(!sc_j5_identity_matches("TEST-ABC-1", NULL));
    assert(!sc_j5_identity_matches("TEST-ABC-1", ""));
    assert(!sc_j5_identity_matches("", ""));
    puts("10 verificacoes de identidade aprovadas, sem ADB.");
    return 0;
}
