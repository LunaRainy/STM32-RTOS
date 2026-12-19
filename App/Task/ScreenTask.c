#include "cmsis_os2.h"
#include "OLED.h"
#include "sensor.h"
#include "app_state.h"

extern osMessageQueueId_t sensorQueueScreenHandle;

void StartScreenTask(void *argument)
{
    (void)argument;
    static char *const labels[] = {"NORMAL    ","HOT       ","ADC INIT  ","DMA STALE ","NTC RANGE "};
    SensorData_t s;
    OLED_Init();
    uint8_t visible = 1;
    for (;;) {
        if (osMessageQueueGet(sensorQueueScreenHandle,&s,NULL,osWaitForever) != osOK) continue;
        if (!g_ctrl.OLED_State) {
            if (visible) OLED_Clear();
            visible = 0;
            continue;
        }
        visible = 1;
        OLED_ShowString(1,1,"Light:");
        if (s.status == ADC_INIT || s.status == DMA_STALE) {
            OLED_ShowString(1,7,"--- ");
        } else {
            OLED_ShowNum(1,7,s.brightness,3);
            OLED_ShowString(1,10,"%");
        }
        OLED_ShowString(2,1,"Temp:");
        if (s.status > HOT) {
            OLED_ShowString(2,6," --.- ");
        } else {
            int t = s.temp < 0 ? -s.temp : s.temp;
            OLED_ShowString(2,6,s.temp < 0 ? "-" : " ");
            OLED_ShowNum(2,7,t/10,2);
            OLED_ShowString(2,9,".");
            OLED_ShowNum(2,10,t%10,1);
            OLED_ShowString(2,11,"C");
        }
        OLED_ShowString(3,1,s.enabled ? "LED ARMED" : "LED MUTED");
        OLED_ShowString(4,1,labels[s.status]);
    }
}

