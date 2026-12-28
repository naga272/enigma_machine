#include "utilities/shell/ifconfig/ifconfig.h"
#include "utilities/video/kprintf.h"
#include "utilities/net/net.h"
#include "utilities/conversion/conversion.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("comando IFCONFIG");


extern u32 act_num_netif;

u8 ifconfig(void)
{
    for (size_t idx = 0; idx < act_num_netif; idx++) {
        netif_t netif = netifs[idx];

        struct pci_device* nic = netif.nic;

        // riduzione accessi in ram
        net_ops_t* priv_methods = (net_ops_t*) nic->priv_methods;

        kprintf(
            "\n=== NIC NUMBER %i ===\nName: %s\nVendor: %s\nBar 0: %x\n",
            idx + 1,
            priv_methods->get_name_dev(nic),
            priv_methods->get_vendor_dev(nic),
            priv_methods->get_bar0_dev(nic)
        );

        priv_methods->print_mac(nic);

        uchar *ipv4 = (uchar*) (&netif.ip);
        uchar *gateway = (uchar*) (&netif.gateway);

        kprintf(
            "IPv4: %i.%i.%i.%i/%i\n"
            "gateway: %i.%i.%i.%i\n",
            ipv4[3], ipv4[2], ipv4[1], ipv4[0],
            mask_to_prefix(netif.mask),
            gateway[3], gateway[2], gateway[1], gateway[0]
        );
    }

    print((uchar*) "\n>>> ");
    return 1;
}
