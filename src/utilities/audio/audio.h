#ifndef AUDIO_H
#define AUDIO_H

#include "utilities/pci/pci.h"
#include "utilities/drivers/ac97.h"


void init_multimedia(void);
i32 vset_volume_audio(u8 percent);
i32 vget_volume_audio();
i32 vplay_audio(i16* samples, u32 tot);
i32 vstop_audio(void);


extern void init_multimedia(void);
extern i32 vset_volume_audio(u8 percent);
extern i32 vget_volume_audio();
extern i32 vplay_audio(i16* samples, u32 tot);
extern i32 vstop_audio(void);


typedef struct audio_ops {
    uchar* (*get_name_dev)(struct pci_device*);
    uchar* (*get_vendor_dev)(struct pci_device*);

    // bars
    u16 (*get_bar0)(struct pci_device*);
    u16 (*get_bar1)(struct pci_device*);

    // 0 = muto, 100 = massimo
    void (*set_volume)(struct pci_device*, u8 percent);
    u8 (*get_volume)(struct pci_device*);

    // campioni a 16 bit, stereo, 48 kHz. ret: 0 oppure errore
    i32 (*play)(struct pci_device*, i16* samples, u32 tot);
    void (*stop)(struct pci_device*);
} audio_ops_t;


#endif