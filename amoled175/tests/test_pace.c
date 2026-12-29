#include <assert.h>
#include <stdio.h>
#include "pace175.h"

int main(void) {
    refresh175_t r={0};
    uint32_t t=UINT32_MAX-400;
    assert(!refresh175_fresh(r,t));
    refresh175_edge(&r,t);
    assert(!refresh175_fresh(r,t));
    t+=16825;
    refresh175_edge(&r,t);
    assert(r.period==16825 && refresh175_fresh(r,t));
    refresh175_edge(&r,t+50);
    refresh175_edge(&r,t+50+33650);
    assert(r.period==16825);
    assert(!refresh175_fresh(r,r.last+3*r.period));
    pace175_t p={0};
    r.edges=UINT32_MAX-1;
    assert(pace175_next(&p,r,14000)==UINT32_MAX);
    r.edges++;
    assert(pace175_next(&p,r,21000)==1);
    /* Two consecutive overruns to slow, three good frames to recover. */
    const uint32_t work[]={28000,16000,28000,28000,14000,14000,14000};
    const uint32_t stride[]={2,2,2,3,3,3,2};
    for(unsigned i=0;i<sizeof(work)/sizeof(*work);i++) {
        r.edges=p.edge+1;
        uint32_t before=p.edge;
        assert(pace175_next(&p,r,work[i])==before+stride[i]);
    }
    r.edges+=90;
    assert(pace175_next(&p,r,14000)==r.edges+1);
    /* 6000 frames over a jittery 59.4 Hz input, no drift or catch-up. */
    uint32_t start=p.edge;
    for(unsigned i=0;i<6000;i++) {
        r.edges=p.edge;
        refresh175_edge(&r,r.last+16825+(i%3)*70-70);
        assert(refresh175_fresh(r,r.last+3000));
        assert(pace175_next(&p,r,17500)==start+(i+1)*2);
    }
    puts("OK · TE CO5300, 6000 cuadros simulados, saturación, recuperación y desbordamiento");
}
