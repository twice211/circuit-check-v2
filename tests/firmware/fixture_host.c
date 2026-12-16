/* Offline adapter: Python validates the capture; only the firmware decides. */
#include <stdio.h>
#include <stdint.h>
#include "fixture.h"

int main(void)
{
    FixtureFilter filter = {0};
    unsigned valid, pa5, pa4;
    int n;
    while ((n = scanf("%u%u%u", &valid, &pa5, &pa4)) != EOF)
    {
        if (n != 3 || valid > 1 || pa5 > UINT16_MAX || pa4 > UINT16_MAX)
            return 2;
        puts(fixture_name(fixture_update(&filter, valid, (uint16_t)pa5, (uint16_t)pa4)));
    }
    return ferror(stdin) || ferror(stdout);
}
