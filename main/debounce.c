/*
 * debounce.c
 * Eager per key debounce (a change is adopted immediately, then changes are locked out for DEBOUNCE_SCANS scans)
 * Author: Armin Samaei
 */

#include "debounce.h"
#include "keymatrix.h"
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    bool state; // Debounced state
    uint8_t lockout; // Scans left before changes are accepted again
} debounce_t;

/* Defaults to off state */
static debounce_t keys_db[KEYMATRIX_NUM_KEYS];

static bool debounce_update(debounce_t *d, bool raw) {
    // Currently in Lockout (ignore changes, return stable state)
    if (d->lockout > 0) {
        d->lockout--;
        return d->state;
    }
    // Eagerly adopt change
    if (raw != d->state) {
        d->state = raw;
        d->lockout = DEBOUNCE_SCANS;
    }
    return d->state;
}

uint32_t debounce(uint32_t raw_keys) {
    uint32_t debounced = 0;
    for (size_t i = 0; i < KEYMATRIX_NUM_KEYS; i++) {
        bool raw = (raw_keys >> i) & 1u;
        if (debounce_update(&keys_db[i], raw)) {
            debounced |= 1u << i;
        }
    }
    return debounced;
}
