#ifndef NET_H
#define NET_H

#include "utilities/video/video.h"
#include "utilities/pci/pci.h"
#include "utilities/io/io.h"

#include "utilities/net/ethernet/arp/arp.h"
#include "utilities/net/internet/internet.h"


void init_scheda_rete();
extern void init_scheda_rete();

i32 vrecv_nic(struct pci_device* nic, void* data, u32 len);
i32 vsend_nic(struct pci_device* nic, void* data, u32 len);

extern i32 vsend_nic(struct pci_device* nic, void* data, u32 len);
extern i32 vrecv_nic(struct pci_device* nic, void* data, u32 len);

typedef struct net_ops {
    uchar* (*get_name_dev) (struct pci_device*);
    uchar* (*get_vendor_dev) (struct pci_device*);

    u8* (*get_mac_addr_dev) (struct pci_device*);

    i32 (*send) (struct pci_device*, void*, u32);
    i32 (*recv) (struct pci_device*, void*, u32);

    void (*reset) (struct pci_device*);
    void (*power_on) (struct pci_device*);
    void (*init_rx_buffer) (struct pci_device*);
    void (*init_tx_buffer) (struct pci_device*);
    void (*print_mac) (struct pci_device*);

    i32 (*get_bar0_dev) (struct pci_device*);
} net_ops_t;


#define IS_RTL8139_CHIP(nic) (nic->vendor == 0x10EC && nic->device == 0x8139)
#define IS_E1000_CHIP(nic) (nic->vendor == 0x8086 && nic->device == 0x100E)

#define MAX_NETIF 4

typedef struct netif {
    struct pci_device* nic;   // scheda e driver
    u32 ip;
    u32 mask;
    u32 gateway;              // 0 = nessun gateway
} netif_t;

// definite in net.c
extern netif_t netifs[MAX_NETIF];
extern u32 act_num_netif;

#endif