#define PROBE_OHM_SIMPLE 1
#include "resistance.h"
#include <assert.h>
#include <stdio.h>
static void pair(uint16_t s[32], uint16_t x[32], unsigned n, unsigned sv, unsigned xv)
{ for (unsigned i = 0; i < n; ++i) { s[i] = sv; x[i] = xv; } }
int main(void)
{
    for (unsigned n = 10; n <= 32; n += 22)
    {
        uint16_t s[32], x[32];
        OhmSimple f = {0};
        pair(s,x,n,1638,816);
        assert(ohm_simple_update(&f,1,s,x,n).state == OHM_WAIT);
        assert(ohm_simple_update(&f,1,s,x,n).state == OHM_WAIT);
        OhmResult r = ohm_simple_update(&f,1,s,x,n);
        assert(r.state == OHM_IN_RANGE && r.ohm == 9927);
        for (unsigned i = 0; i < n; ++i)
        {
            x[i] = 0;
            s[n-1-i] = 4095;
            r = ohm_simple_update(&f,1,s,x,n);
            assert(r.state == OHM_IN_RANGE && r.ohm == 9927);
            x[i] = 816; s[n-1-i] = 1638;
        }
        for (unsigned i = 0; i < n; ++i) x[i] = (i%2 ? 830 : 802);
        r = ohm_simple_update(&f,1,s,x,n);
        assert(r.state == OHM_ESTIMATE_NOISY && r.ohm == 9927);
        for (unsigned i = 0; i < n; ++i) x[i] = (i%2 ? 1032 : 600);
        r = ohm_simple_update(&f,1,s,x,n);
        assert(r.state == OHM_UNSTABLE && !ohm_has_value(r));
        pair(s,x,n,1638,816);
        assert(ohm_simple_update(&f,1,x,s,n).state == OHM_INVALID);
        assert(ohm_simple_update(&f,0,0,0,n).state == OHM_INVALID);
        pair(s,x,n,2048,2046);
        assert(ohm_simple_update(&f,1,s,x,n).state == OHM_OPEN);
        pair(s,x,n,1572,620);
        assert(ohm_simple_update(&f,1,s,x,n).state == OHM_WAIT);
        pair(s,x,n,1732,1100);
        assert(ohm_simple_update(&f,1,s,x,n).state == OHM_WAIT);
        pair(s,x,n,1638,816);
        assert(ohm_simple_update(&f,1,s,x,n).state == OHM_UNSTABLE);
        assert(ohm_simple_update(&f,1,s,x,n).state == OHM_UNSTABLE);
        r = ohm_simple_update(&f,1,s,x,n);
        assert(r.state == OHM_IN_RANGE && r.ohm == 9927);
    }
    puts("PASS (10/32 samples): known ratio, every isolated spike position, moderate and severe noise, wrong order, ADC failure, near-open, severe temporal disagreement, recovery");
}
