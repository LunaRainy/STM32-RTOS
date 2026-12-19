#ifndef SENSOR_H
#define SENSOR_H
#include <stdint.h>

enum { NORMAL, HOT, ADC_INIT, DMA_STALE, NTC_RANGE };
typedef struct {
    uint32_t seq;
    uint16_t raw;
    int16_t temp; /* tenths of a degree C, valid only in NORMAL or HOT */
    uint8_t brightness, status, enabled, reserved;
} SensorData_t;

/* CubeMX regenerates queue item sizes as literal 12. */
typedef char CheckQueueSize[sizeof(SensorData_t)==12 ? 1 : -1];
#endif
