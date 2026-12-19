#ifndef CONTROL_RX_H
#define CONTROL_RX_H
#include <stdint.h>

#define RX_GAP_MS 50u
typedef struct {
    uint32_t last_ms;
    uint32_t accepted, malformed, timeouts;
    uint8_t pos, header, value;
} ControlRx;

/* CRC-8/SMBUS over header and value, MSB first. */
static inline uint8_t control_crc(uint8_t header, uint8_t value)
{
    uint8_t crc = header;
    for (unsigned i = 0; i < 16; ++i) {
        if (i == 8) crc ^= value;
        crc = (uint8_t)((crc << 1) ^ ((crc & 0x80) ? 7 : 0));
    }
    return crc;
}

/* Single producer. Return -1 until a complete valid command arrives. */
static inline int control_feed(ControlRx *rx, uint8_t b, uint32_t now)
{
    if (rx->pos && now - rx->last_ms >= RX_GAP_MS) {
        rx->timeouts++;
        rx->pos = 0;
    }
    rx->last_ms = now;
    switch (rx->pos) {
    case 1:
        if (b <= 1) {
            rx->value = b;
            rx->pos++;
            return -1;
        }
        break;
    case 2:
        if (b == (rx->header == 0xaa ? 0xff : control_crc(rx->header, rx->value))) {
            rx->pos++;
            return -1;
        }
        break;
    case 3:
        if (b == 13) {
            rx->pos++;
            return -1;
        }
        break;
    case 4:
        if (b == 10) {
            rx->pos = 0;
            rx->accepted++;
            return rx->value;
        }
        break;
    default:
        break;
    }
    /* A bad suffix may itself start the next frame. */
    if (rx->pos) rx->malformed++;
    rx->pos = 0;
    if (b == 0xaa || b == 0xa5) {
        rx->header = b;
        rx->pos = 1;
    }
    return -1;
}
#endif
