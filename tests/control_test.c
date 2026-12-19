#include <assert.h>
#include <stdio.h>
#include "control_rx.h"

static const uint8_t frames[][5] = {
    {0xaa,0,255,13,10}, {0xaa,1,255,13,10},
    {0xa5,0,0x59,13,10}, {0xa5,1,0x5e,13,10}
};

static void valid(ControlRx *r, unsigned n, uint32_t start)
{
    for (unsigned j=0;j<5;j++)
        assert(control_feed(r,frames[n][j],start+j)==(j==4 ? (int)(n%2) : -1));
}

int main(void)
{
    ControlRx stream={0};
    unsigned rejected=0;
    for (unsigned n=0;n<4;n++) {
        valid(&stream,n,n*5);
        for (unsigned k=0;k<5;k++) {
            for (unsigned b=0;b<256;b++) {
                if (b==frames[n][k]) continue;
                /* Legacy state inversion is another legal frame. */
                if (n<2 && k==1 && b<2) continue;
                ControlRx r={0};
                for (unsigned j=0;j<5;j++)
                    assert(control_feed(&r,j==k ? b : frames[n][j],j)==-1);
                valid(&r,n,5);
                assert(r.accepted==1);
                rejected++;
            }
        }
        for (unsigned cut=1;cut<5;cut++) {
            ControlRx r={0};
            for (unsigned j=0;j<cut;j++)
                assert(control_feed(&r,frames[n][j],j)==-1);
            valid(&r,n,cut);
            assert(r.malformed==1);
        }
    }
    assert(stream.accepted==4 && rejected==5098);
    ControlRx r={0};
    valid(&r,2,UINT32_MAX-2);
    assert(control_feed(&r,0xaa,10)==-1);
    assert(control_feed(&r,1,60)==-1);
    assert(r.timeouts==1 && r.pos==0);
    valid(&r,3,61);
    puts("PASS: 5098 invalid frames + recovery, 16 truncations, concatenation, timeout, tick wrap");
}
