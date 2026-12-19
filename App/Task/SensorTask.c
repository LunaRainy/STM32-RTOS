#include "cmsis_os2.h"
#include "AD.h"
#include "monitor.h"
#include "app_state.h"

extern osMessageQueueId_t sensorQueueScreenHandle, sensorQueueCommHandle;
volatile uint32_t screenDrops, commDrops;

void StartSensorTask(void *argument)
{
    (void)argument;
    Alarm alarm = {0};
    uint32_t seq = 0, next = osKernelGetTickCount();
    uint8_t init = AD_Init();
    for (;;) {
        next += 500;
        osDelayUntil(next);
        SensorData_t s = {0};
        uint16_t light = 0;
        uint8_t fault = ADC_INIT;
        if (init == AD_OK) {
            fault = AD_Read(&light, &s.raw) ? NORMAL : DMA_STALE;
            if (!fault) s.brightness = 100 - light*100u/4095;
        }
        s.seq = seq++;
        s.enabled = g_ctrl.AlarmEnable;
        evaluate(&alarm, &s, fault);
        HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin,
            s.enabled && s.status != NORMAL ? GPIO_PIN_RESET : GPIO_PIN_SET);
        if (osMessageQueuePut(sensorQueueScreenHandle,&s,0,0) != osOK) screenDrops++;
        if (osMessageQueuePut(sensorQueueCommHandle,&s,0,0) != osOK) commDrops++;
    }
}

