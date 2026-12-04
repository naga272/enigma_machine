#include "utilities/video/drivers/gpu.h"
#include "utilities/video/drivers/virtio_gpu/virtio_gpu.h"
#include "utilities/video/drivers/bochs_vbe/bochs_vbe.h"
#include "utilities/video/kprintf.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("driver manager che si occupa di instradare ai driver corretti i dati ai gpuc");


extern pci_dev_list_t* gpus;
extern void print_hex(size_t);


O3 ainline void init_gpus_driver(struct pci_device* gpuc)
{
    if (IS_VIRTIO_GPU_CHIP(gpuc)) {
        init_virtio(gpuc);
        goto out;
    }
    
    if (IS_BOCHS_VBE(gpuc)) {
        init_bochs_vbe(gpuc);
        goto out;
    }

out:
    return;
}


O3 void init_gpu()
{
    for (size_t idx = 0; idx != gpus->tot_num_device; idx++)
        init_gpus_driver(&gpus->dev[idx]);

    return;
}
