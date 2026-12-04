
#include "utilities/video/drivers/bochs_vbe/bochs_vbe.h"
#include "utilities/memory/heap/malloc.h"
#include "utilities/video/kprintf.h"
#include "utilities/string/string.h"
#include "utilities/video/drivers/gpu.h"
#include "utilities/io/io.h"


#define VBE_INDEX 0x1CE
#define VBE_DATA  0x1CF


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("driver per la gestione e configurazione dei dispositivi virtio");


struct virtq_desc {
    u64 addr;
    u32 len;
    u16 flags;
    u16 next;
};


typedef struct bochs_vbe {
    u64 common_cfg;
    u64 notify_cfg;
    u64 isr_cfg;
    u64 device_cfg;

    struct virtq_desc *desc;

    u16 queue_size;

    void* framebuffer;

    u32 width;
    u32 height;

    u32 io_base;
} bochs_vbe_t;



O3 ainline uchar* get_name_dev_bochs_vbe(struct pci_device* gpu)
{
    return (uchar*) "bochs-vbe";
}


O3 ainline uchar* get_vendor_dev_bochs_vbe(struct pci_device* gpu)
{
    return (uchar*) "QEMU";
}


O3 ainline i32 get_bar0_dev_bochs_vbe(struct pci_device* gpu)
{
    return gpu->bar[0].addr;
}


O3 ainline void __del__bochs_vbe_gpu(struct pci_device* gpu)
{
    kfree(gpu->priv);
    kfree(gpu->priv_methods);
    kfree(gpu);
}


void init_bochs_vbe(struct pci_device* gpu)
{
    /*
    kprintf(
        "\nbar 0: %p\nbar 1: %p\n",
        gpu->bar[0].addr,
        gpu->bar[1].addr
    );*/

    bochs_vbe_t* bochs_vbe = kcalloc(sizeof(bochs_vbe_t));

    if (!bochs_vbe)
        set_message_x_panic((uchar*) "Error alloc bochs_vbe gpu");

    gpu_ops_t* vga_ops_t = kcalloc(sizeof(gpu_ops_t));
    
    if (!vga_ops_t)
        set_message_x_panic((uchar*) "Error alloc gpu_ops");

    bochs_vbe->io_base = gpu->bar[0].addr;

    vga_ops_t->get_name_dev = get_name_dev_bochs_vbe;
    vga_ops_t->get_vendor_dev = get_vendor_dev_bochs_vbe;
    vga_ops_t->get_bar0_dev = get_bar0_dev_bochs_vbe;
    vga_ops_t->__del__ = __del__bochs_vbe_gpu;

    gpu->priv = bochs_vbe;
    gpu->priv_methods = vga_ops_t;
}
