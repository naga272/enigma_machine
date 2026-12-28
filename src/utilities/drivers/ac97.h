#ifndef AC97_H
#define AC97_H

#include "utilities/pci/pci.h"

/*
* struct ac97_bd - Descrittore di buffer (BD) per il DMA AC'97
* @addr: indirizzo fisico dei campioni
* @samples: numero campioni (sinistra + destra)
* @flags: flag controllo descrittore set a 0
*/
typedef struct ac97_bd {
    u32 addr;
    u16 samples;
    u16 flags;
} __attribute__((packed)) ac97_bd_t;


/*
* @percent: volume impostato in percentuale
* @bar0: indirizzo base I/O del mixer
* @bar1: indirizzo base I/O del bus master
* @bdl: array di descrittori
*/
typedef struct ac97 {
    u8 percent;
    u16 bar0;
    u16 bar1;

    ac97_bd_t bdl[32] __attribute__((aligned(8)));
} ac97_t;


void init_ac97(struct pci_device*);
extern void init_ac97(struct pci_device*);

#endif
