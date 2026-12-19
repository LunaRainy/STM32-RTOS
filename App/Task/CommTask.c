#include "cmsis_os2.h"
#include "sensor.h"
#include <stdio.h>
#include "Serial.h"

extern osMessageQueueId_t sensorQueueCommHandle;
volatile uint32_t txErrors;

void StartCommTask(void *argument)
{
    (void)argument;
    Serial_Init();
    SensorData_t s;
    char buf[64];
    for (;;) {
        if (osMessageQueueGet(sensorQueueCommHandle,&s,NULL,osWaitForever) != osOK) continue;
        int len = snprintf(buf,sizeof buf,"ENV1,%lu,%u,%d,%u,%u,%u\r\n",
            (unsigned long)s.seq,(unsigned)s.raw,(int)s.temp,
            (unsigned)s.brightness,(unsigned)s.status,(unsigned)s.enabled);
        if (len <= 0 || len >= (int)sizeof buf ||
            HAL_UART_Transmit(&huart1,(uint8_t*)buf,(uint16_t)len,100) != HAL_OK)
            txErrors++;
    }
}

