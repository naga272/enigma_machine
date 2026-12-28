#ifndef TSC_H
#define TSC_H

#include "config.h"

u32 tsc_elapsed_ms(u64 start);
void tsc_calibrate(void);

extern u32 tsc_elapsed_ms(u64 start);
extern void tsc_calibrate(void);

extern u64 tsc_per_ms;


#define PIT_HZ          1193182
#define CALIBRATE_MS    10
#define CALIBRATE_COUNT (PIT_HZ / (1000 / CALIBRATE_MS))   // 11932


O3 ainline u64 rdtsc(void)
{
    u32 lo, hi;
    asm volatile(
        "rdtsc" : "=a"(lo), "=d"(hi)
    );
    return ((u64) hi << 32) | lo;
}

#endif