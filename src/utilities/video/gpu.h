#ifndef GPU_H
#define GPU_H

#include "config.h"
#include "utilities/pci/pci.h"

void init_gpu(void);


typedef struct gpu_ops {
    uchar*  (*get_name_dev)     (struct pci_device* gpu);
    uchar*  (*get_vendor_dev)   (struct pci_device* gpu);
    i32     (*get_bar0_dev)     (struct pci_device* gpu);
    void    (*__del__)          (struct pci_device* gpu);
} gpu_ops_t;


#define IS_VIRTIO_GPU_CHIP(gpuc) (gpuc->vendor == 0x1AF4 && gpuc->device == 0x1050)
#define IS_BOCHS_VBE(gpuc) (gpuc->vendor == 0x1234 && gpuc->device == 0x1111)

#endif
