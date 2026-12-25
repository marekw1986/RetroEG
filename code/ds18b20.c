#include "mc6840.h"
#include "modbus.h"
#include "onewire.h"
#include "ds18b20.h"
#include "io.h"

#define DS18B20_CMD_SKIP_ROM     0xCC
#define DS18B20_CMD_CONVERT_T    0x44
#define DS18B20_CMD_READ_SCRATCH 0xBE

#define SCRATCHPAD_LEN    9
#define SCRATCHPAD_CONFIG 4

#define TICK_20S    20000
#define TICK_750MS  750

typedef enum {
    DS_IDLE,
    DS_CONVERTING,
    DS_READING
} ds18b20_state_t;

static ds18b20_state_t state = DS_IDLE;
static uint32_t ds18b20_timer;
static int32_t  last_millic;
static uint8_t  last_valid = 0;

/* Dallas/Maxim CRC-8 (x^8 + x^5 + x^4 + 1, LSB first) */
static uint8_t ds18b20_crc8(const uint8_t *buf, uint8_t len) {
    uint8_t crc = 0;
    uint8_t i;
    while (len--) {
        crc ^= *buf++;
        for (i = 0; i < 8; i++) {
            if (crc & 0x01) crc = (crc >> 1) ^ 0x8C;
            else crc >>= 1;
        }
    }
    return crc;
}

/* Reads the whole scratchpad. Returns 1 only if the data can be trusted. */
static uint8_t ds18b20_read_scratchpad(uint8_t *buf) {
    uint8_t i;
    if (!ow_reset()) return 0;
    ow_write_byte(DS18B20_CMD_SKIP_ROM);
    ow_write_byte(DS18B20_CMD_READ_SCRATCH);
    for (i = 0; i < SCRATCHPAD_LEN; i++) buf[i] = ow_read_byte();
    /* All zeros (bus shorted to ground) has a valid CRC, so also check the
     * low 5 bits of the configuration register, which always read as 1. */
    if ((buf[SCRATCHPAD_CONFIG] & 0x1F) != 0x1F) return 0;
    return ds18b20_crc8(buf, SCRATCHPAD_LEN - 1) == buf[SCRATCHPAD_LEN - 1];
}

void handle_ds18b20_poll(void) {
    switch (state) {
        case DS_IDLE:
            if ((uint16_t)(millis()-ds18b20_timer) > TICK_20S) {
                if (ow_reset()) {
                    ow_write_byte(DS18B20_CMD_SKIP_ROM);
                    ow_write_byte(DS18B20_CMD_CONVERT_T);
                    ds18b20_timer = millis();
                    state = DS_CONVERTING;
                } else {
                    ds18b20_timer = millis();   /* retry again in 30s */
                }
            }
            break;

        case DS_CONVERTING:
            /* Don't poll ow_read_bit() in a tight spin here - either
             * check it occasionally (every few main-loop passes) or
             * just wait out a fixed ~750ms via tick comparison, since
             * you don't need the earliest-possible result. */
            if ((uint16_t)(millis()-ds18b20_timer) > TICK_750MS) {
                state = DS_READING;
            }
            break;

        case DS_READING: {
            uint8_t scratch[SCRATCHPAD_LEN];
            /* On a bad read the previous value and its timestamp are kept */
            if (ds18b20_read_scratchpad(scratch)) {
                last_millic = ((int32_t)(int16_t)(((uint16_t)scratch[1] << 8) | scratch[0]) * 625) / 10;
                modbus_set_ds18b20_temp(last_millic);
                last_valid = 1;
            }
            ds18b20_timer = millis();
            state = DS_IDLE;
            break;
        }
    }
}

uint8_t ds18b20_get_last(int32_t *millic) {
    if (!last_valid) return 0;
    *millic = last_millic;
    return 1;
}
