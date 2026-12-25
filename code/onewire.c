#include "onewire.h"

/* ow_reset(), ow_write_bit() and ow_read_bit() are timing critical and
 * live in owbits.s. */

void ow_write_byte(uint8_t data) {
    uint8_t i;
    for (i = 0; i < 8; i++) {
        ow_write_bit(data & 0x01);
        data >>= 1;
    }
}

uint8_t ow_read_byte(void) {
    uint8_t i, data = 0;
    for (i = 0; i < 8; i++) {
        data >>= 1;
        if (ow_read_bit()) {
            data |= 0x80;
        }
    }
    return data;
}
