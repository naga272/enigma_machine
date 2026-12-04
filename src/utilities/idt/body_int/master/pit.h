#ifndef PIT_H
#define PIT_H

#include "config.h"

extern void do_pit();
extern void init_hardware_pit();

#define PIT_FREQ 1193182

// frequenza
#define HZ 20

// ogni 1 / 20 S = 0,05 = 50 ms
#define PIT_DIV (PIT_FREQ / HZ)

// definite in idt.c, le scrive int20h_handler
extern volatile u32 pit_ticks;
extern volatile u8 entry_dict_arp_flag;

#endif