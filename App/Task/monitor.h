#ifndef MONITOR_H
#define MONITOR_H
#include "sensor.h"

typedef struct { uint8_t hot, count; } Alarm;

/* 10k pull-up, 10k B3950 NTC to ground. -10 to 80 C, 5 C steps. */
static inline int16_t temperature(uint16_t raw)
{
    static const uint16_t codes[] = { 3495, 3337, 3156, 2955, 2738, 2510, 2278, 2048, 1825, 1614, 1419, 1241, 1081, 940, 815, 707, 613, 532, 462 };
    for (int i=1; i<19; ++i) {
        if (raw >= codes[i]) {
            int width = codes[i-1] - codes[i];
            return (int16_t)(-100 + (i-1)*50 +
                ((codes[i-1]-raw)*50 + width/2)/width);
        }
    }
    return 800;
}

static inline void evaluate(Alarm *a, SensorData_t *s, uint8_t fault)
{
    s->temp = 0;
    if (!fault && (s->raw < 462 || s->raw > 3495)) fault = NTC_RANGE;
    if (fault) {
        a->count = 0; /* retain the previous hot latch across outages */
        s->status = fault;
        return;
    }
    s->temp = temperature(s->raw);
    if (a->hot ? s->temp <= 320 : s->temp >= 350) {
        if (++a->count == 3) {
            a->hot ^= 1;
            a->count = 0;
        }
    } else {
        a->count = 0;
    }
    s->status = a->hot ? HOT : NORMAL;
}
#endif
