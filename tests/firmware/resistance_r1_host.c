#include <assert.h>
#include <stdio.h>
#define PROBE_OHM_R1 1
#include "resistance.h"
static void fill(uint16_t *p,unsigned n,uint16_t val){for(unsigned i=0;i<n;i++)p[i]=val;}
int main(void){
    for(unsigned n=10;n<=32;n+=22){
        OhmFilter f={0}; uint16_t s[32], x[32]; fill(s,n,1638);fill(x,n,816);
        assert(ohm_r1_update(&f,s,x,n).state==OHM_WAIT);
        assert(ohm_r1_update(&f,s,x,n).state==OHM_WAIT);
        OhmResult r=ohm_r1_update(&f,s,x,n);
        assert(r.state==OHM_IN_RANGE && r.ohm==9927);
        for(unsigned i=0;i<n;i++){
            s[i]=1638+32; x[n-1-i]=816-32;
            assert(ohm_r1_update(&f,s,x,n).ohm==9927);
            s[i]=1638; x[n-1-i]=816;
        }
        s[2]+=65; assert(ohm_r1_update(&f,s,x,n).state==OHM_UNSTABLE);
        s[2]=s[3]=1638+32; assert(ohm_r1_update(&f,s,x,n).state==OHM_UNSTABLE);
        s[2]=1638-10; s[3]=1638+10; assert(ohm_r1_update(&f,s,x,n).state==OHM_UNSTABLE);
        fill(s,n,1638); assert(ohm_r1_update(&f,s,x,n).state==OHM_WAIT);
        assert(ohm_r1_update(&f,x,s,n).state==OHM_INVALID);
        assert(ohm_r1_update(&f,s,x,0).state==OHM_INVALID);
        fill(s,n,2048); fill(x,n,2048);
        for(int t=0;t<3;t++)r=ohm_r1_update(&f,s,x,n);
        assert(r.state==OHM_OPEN && r.ohm==0);
    }
    puts("PASS synthetic 10/32: 9927 ohm; stable, each spike position both polarities, repeated/ambiguous/large transients, swapped inputs, open, reset.");
}
