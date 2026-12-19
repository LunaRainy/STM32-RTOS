#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "monitor.h"

int main(void)
{
    double worst = 0;
    for (int x=462; x<=3495; ++x) {
        double ref = 1/(1/298.15 + log(x/(4095.0-x))/3950) - 273.15;
        double err = fabs(temperature(x)/10.0 - ref);
        if (err > worst) worst = err;
        if (x>462) assert(temperature(x)<=temperature(x-1));
    }
    assert(worst < 0.2);
    Alarm a = {0};
    SensorData_t s = {0};
    s.raw = 1614;
    evaluate(&a,&s,0);
    evaluate(&a,&s,0);
    assert(s.status==NORMAL);
    evaluate(&a,&s,DMA_STALE);
    assert(s.status==DMA_STALE && !a.count);
    for (int i=0;i<3;i++) {
        evaluate(&a,&s,0);
        assert(s.status==(i==2 ? HOT : NORMAL));
    }
    s.raw = 1700;
    for (int i=0;i<4;i++) evaluate(&a,&s,0);
    assert(s.status==HOT);
    for (int i=0;i<4096;i++) {
        s.raw = i;
        Alarm fresh = {0};
        evaluate(&fresh,&s,0);
        assert((s.status==NTC_RANGE)==(i<462 || i>3495));
    }
    s.raw = 4095;
    evaluate(&a,&s,0);
    assert(s.status==NTC_RANGE && a.hot);
    s.raw = 1825;
    for (int i=0;i<3;i++) {
        evaluate(&a,&s,0);
        assert(s.status==(i==2 ? NORMAL : HOT));
    }
    evaluate(&a,&s,ADC_INIT);
    assert(s.status==ADC_INIT);
    printf("PASS 4096 codes, hysteresis, faults; max model deviation %.5f C\n",worst);
}
