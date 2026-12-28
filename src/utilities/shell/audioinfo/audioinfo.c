#include "utilities/pci/pci.h"
#include "utilities/audio/audio.h"
#include "utilities/video/kprintf.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione comando AUDIOINFO, consente di visualizzare le informazioni sui dispositivi di uscita audio");


u8 audioinfo(void)
{
    if (!mmcs)
        return 1;

    for (size_t idx = 0; idx < mmcs->tot_num_device; idx++) {
        struct pci_device* dev = &mmcs->dev[idx];

        audio_ops_t* audio_ops = (audio_ops_t*) dev->priv_methods;

        if (!audio_ops)
            continue;

        kprintf(
            "\n====== Scheda audio ======\nname dev: %s\nvendor: %s\nbar0: %x\tbar1: %x\nvolume: %i\n",
            audio_ops->get_name_dev(dev),
            audio_ops->get_vendor_dev(dev),
            audio_ops->get_bar0(dev),
            audio_ops->get_bar1(dev),
            audio_ops->get_volume(dev)
        );
    }
    return 1;
}
