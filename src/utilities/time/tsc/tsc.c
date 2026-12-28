#include "utilities/time/tsc/tsc.h"
#include "utilities/io/io.h"


u64 tsc_per_ms = 0;


O3 u32 tsc_elapsed_ms(u64 start)
{
    // ms passati da start (valore di rdtsc). 0 se tsc non calibrato: evita la divisione per 0
    if (!tsc_per_ms)
        return 0;

    return (u32) ((rdtsc() - start) / tsc_per_ms);
}


void tsc_calibrate(void)
{
    // gate del canale 2 a 1 (bit 0), speaker spento (bit 1 a 0)
    outb(0x61, (insb(0x61) & ~0x02) | 0x01);

    // canale 2, byte basso poi alto, modo 0 (OUT2 a 1 quando il conteggio arriva a 0)
    outb(0x43, 0xB0);
    outb(0x42, CALIBRATE_COUNT & 0xFF);
    outb(0x42, (CALIBRATE_COUNT >> 8) & 0xFF);

    u64 start = rdtsc();

    // bit 5 di 0x61 = OUT2: passa a 1 dopo esattamente 10 ms
    while (!(insb(0x61) & 0x20))
        ;

    tsc_per_ms = (rdtsc() - start) / CALIBRATE_MS;
}