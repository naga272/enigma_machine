
#include "utilities/video/drivers/gpu.h"
#include "utilities/video/drivers/virtio_gpu/virtio_gpu.h"
#include "utilities/memory/heap/malloc.h"
#include "utilities/video/kprintf.h"
#include "utilities/string/string.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("driver per la gestione e configurazione dei dispositivi virtio");


extern pci_dev_list_t* gpus;

// lo uso per debug
extern void set_message_x_panic(uchar* msg);


O3 ainline uchar* get_name_dev_virtio_gpu(struct pci_device* gpu)
{
    return (uchar*) "virtio-gpu";
}


O3 ainline uchar* get_vendor_dev_virtio_gpu(struct pci_device* gpu)
{
    return (uchar*) "Virtio";
}


void virtio_find_capabilities(struct pci_device* gpu)
{

}


void __del__virtio_gpu(struct pci_device* gpu)
{
    kfree(gpu->priv);
    kfree(gpu->priv_methods);
    kfree(gpu);
}


i32 get_bar0_dev_virtio_gpu(struct pci_device* gpu)
{
    return ((virtio_gpu_t*) gpu->priv)->io_base;
}


void init_virtio(struct pci_device* gpu)
{
    /*
    kprintf(
        "\nbar 0: %p\nbar 1: %p\n",
        gpu->bar[0].addr,
        gpu->bar[1].addr
    );*/

    virtio_gpu_t* virtio = kcalloc(sizeof(virtio_gpu_t));

    if (!virtio)
        set_message_x_panic((uchar*) "Error alloc virtio gpu");

    gpu_ops_t* gpu_ops = kcalloc(sizeof(gpu_ops_t));
    
    if (!gpu_ops)
        set_message_x_panic((uchar*) "Error alloc gpu_ops");

    virtio->io_base = (u32) gpu->bar[0].addr;

    gpu_ops->get_name_dev = get_name_dev_virtio_gpu;
    gpu_ops->get_vendor_dev = get_vendor_dev_virtio_gpu;
    gpu_ops->get_bar0_dev = get_bar0_dev_virtio_gpu;
    gpu_ops->__del__ = __del__virtio_gpu;

    gpu->priv = virtio;
    gpu->priv_methods = gpu_ops;
}
