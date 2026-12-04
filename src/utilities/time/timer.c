// cronometro basato sul tsc (vedi timer.h)
#include "utilities/time/timer.h"
#include "utilities/time/tsc/tsc.h"
#include "utilities/video/kprintf.h"


/*
crono_t c;
crono_start(&c, "pci");

search_all_device_pci();

crono_print(&c); // stop + view result
*/


void crono_start(crono_t* c, const char* name)
{
    c->name = name;
    c->start = rdtsc();
}


u32 crono_stop_us(crono_t* c)
{
    // tsc_per_ms / 1000 = cicli per us:
    // si moltiplica prima per non perdere precisione
    if (!tsc_per_ms)
        return 0;

    return (u32) ((rdtsc() - c->start) * 1000 / tsc_per_ms);
}


void crono_print_ms(crono_t* c)
{
    kprintf("%s: %d ms\n", c->name, crono_stop_us(c) / 1000);
}


void crono_print(crono_t* c)
{
    kprintf("%s: %d us\n", c->name, crono_stop_us(c));
}
