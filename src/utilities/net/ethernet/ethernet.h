#ifndef ETHERNET_H
#define ETHERNET_H

#include "utilities/net/net.h"
#include "config.h"


#define PROTOCOL_ARP  0x0806
#define PROTOCOL_IPV4 0x0800
#define PROTOCOL_IPV6 0x08DD


struct ethernet_frame {
    u8 dst[6];
    u8 src[6];
    u16 ethertype;
    u8 payload[];       // dimensione variabile
} __attribute__((packed));

struct netif;

i32 ethernet_send(netif_t* iface, u8* dst, u16 ethertype, void* payload, u32 payload_len);
extern i32 ethernet_send(netif_t* iface, u8* dst, u16 ethertype, void* payload, u32 payload_len);

void ethernet_dispatcher(struct netif* iface, u8* frame, u32 len);
extern void ethernet_dispatcher(struct netif* iface, u8* frame, u32 len);

void ethernet_recv(void);
extern void ethernet_recv(void);

#endif