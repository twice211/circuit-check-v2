/* Host only. Exhaustive 12-bit ordered pairs and synthetic transition tests.
 * No physical board data or precision claims. */
#include <assert.h>
#include <stdio.h>
#include "resistance.h"

int main(void)
{
    unsigned long accepted = 0;
    for (int s = 0; s < 4096; ++s)
    {
        for (int x = 0; x < 4096; ++x)
        {
            OhmResult q = ohm_estimate((uint16_t)s, (uint16_t)x);
            if (s < 1250 || s > 2200 || 3*s-x < 3890 || 3*s-x > 4300 || x > s+8)
                assert(q.state == OHM_INVALID);
            else if (s-x <= 8)
                assert(q.state == OHM_OPEN);
            else
            {
                double r = (double)PROBE_RREF_OHM * x / (s - x);
                if (r <= 150) assert(q.state == OHM_LOW);
                else if (r < 500) assert(q.state == OHM_GREY);
                else if (r > 100000) assert(q.state == OHM_OVER);
                else
                {
                    assert(q.state == OHM_IN_RANGE && q.ohm >= 500U && q.ohm <= 100000U);
                    assert(q.ohm == (uint32_t)(r + 0.5));
                    ++accepted;
                }
            }
            assert((q.ohm != 0) == (q.state == OHM_IN_RANGE));
        }
    }
    assert(accepted > 0);
    OhmFilter f = {0};
    for (int i = 0; i < 300; ++i)
    {
        OhmResult q = ohm_update(&f, 1, 1638, 819, 16, 16);
        assert(q.state == (i < 2 ? OHM_WAIT : OHM_IN_RANGE));
        assert(q.ohm == (i < 2 ? 0U : PROBE_RREF_OHM));
    }
    assert(ohm_update(&f, 1, 1638, 835, 0, 0).state == OHM_IN_RANGE);
    assert(ohm_update(&f, 1, 1638, 836, 0, 0).state == OHM_WAIT);
    assert(ohm_update(&f, 1, 1638, 836, 17, 0).state == OHM_UNSTABLE);
    assert(ohm_update(&f, 1, 1638, 836, 0, 17).state == OHM_UNSTABLE);
    assert(ohm_update(&f, 1, 1638, 836, 0, 0).state == OHM_WAIT);
    assert(ohm_update(&f, 0, 1638, 836, 0, 0).state == OHM_INVALID);
    assert(ohm_update(&f, 1, 1638, 836, 0, 0).state == OHM_WAIT);
    assert(ohm_update(&f, 1, 1638, 836, 0, 0).state == OHM_WAIT);
    assert(ohm_update(&f, 1, 1638, 836, 0, 0).state == OHM_IN_RANGE);
    assert(ohm_estimate(2048, 2056).state == OHM_OPEN);
    assert(ohm_estimate(2048, 2057).state == OHM_INVALID);
    assert(ohm_estimate(2048, 2040).state == OHM_OPEN);
    assert(ohm_estimate(2048, 2039).state == OHM_OVER);
    assert(ohm_estimate(0, 0).state == OHM_INVALID);
    assert(ohm_estimate(4095, 4095).state == OHM_INVALID);
    assert(ohm_estimate(1365, 0).state == OHM_LOW);
    printf("SYNTHETIC PASS: Rref=%u; 16777216 pairs; %lu numeric; transition/recovery OK\n",
           (unsigned)PROBE_RREF_OHM, accepted);
    return 0;
}
