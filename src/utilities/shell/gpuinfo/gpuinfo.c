#include "utilities/shell/gpuinfo/gpuinfo.h"
#include "utilities/video/kprintf.h"
#include "utilities/pci/pci.h"
#include "utilities/video/drivers/gpu.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione comando GPUINFO, consente di visualizzare le informazioni sulle GPU");


extern pci_dev_list_t* gpus;


u8 gpuinfo()
{ 
    for (size_t idx = 0; idx != gpus->tot_num_device; idx++) {
        struct pci_device* gpu = &gpus->dev[idx];
        
        // riduzione accessi in ram
        gpu_ops_t* priv_methods = (gpu_ops_t*) gpu->priv_methods;

        kprintf(
            "\n=== GPU NUMBER %i ===\nName: %s\nVendor: %s\nBar 0: %x\n",
            idx + 1,
            priv_methods->get_name_dev(gpu),
            priv_methods->get_vendor_dev(gpu),
            priv_methods->get_bar0_dev(gpu)
        );
    }
    print((uchar*) "\n>>> ");
    return 1;
}
