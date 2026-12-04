
#include "utilities/string/string.h"
#include "utilities/conversion/conversion.h"
#include "utilities/net/ethernet/ethernet.h"
#include "utilities/net/net.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione del livello 2 del tcp/ip (link layer)");


/*
* ==== modulo per il LIVELLO 2 TCP/IP (link layer) ====
*
* ethernet_send()    (ethernet.c)
*    v
*  build_frame       (ethernet.c)
*    v
*  vsend_nic()       (net.c)
*    v
*  send_rtl8139()    (rtl8139.c)
*
*
* es:
*
*           ethernet_send()    -> layer 2
*                 |
*            vsend_nic()       -> layer 1
*            /    |    \
*           /     |     \
*   driver_1.c    |      driver_3.c
*                 |
*             driver_2.c
*/


/*
* struct ethernet_frame 
* [dst][src][ethertype][payload]
* @dst: Lo scopo e' di indicare chi e' il destinatario del frame:
* @src: chi invia il frame
* @ethertype: tipo payload (che protocollo viene usato nel payload).
*             NB: big endian (network byte order), usare htons();
* @payload: paccehtto ARP
*
* Es:
* [FF:FF:FF:FF:FF:FF][52:54:00:12:34:56][0x0806][...]
* Significa:
* 52:54:00:12:34:56 manda in broadcast qualcosa in LAN usando il protocollo ARP (0x0806)
*/
O3 i32 ethernet_send(netif_t* iface, u8* dst, u16 ethertype, void* payload, u32 payload_len)
{
    struct pci_device* nic = iface->nic;
    u32 actual_payload_len = payload_len;

    u32 frame_len = sizeof(struct ethernet_frame) + actual_payload_len;

    struct ethernet_frame* frame = kcalloc(frame_len);
    if (!frame) {
        print((uchar*) "kcalloc error frame in ethernet_send");
        return -1;
    }

    u8* mac_offset = ((net_ops_t*) nic->priv_methods)->get_mac_addr_dev(nic);
    
    memcpy(frame->dst, dst, 6);
    memcpy(frame->src, mac_offset, 6);

    frame->ethertype = htons_16b(ethertype);

    memcpy(frame->payload, payload, actual_payload_len);

    i32 response = vsend_nic(nic, frame, frame_len);

    kfree(frame);
    return response;
}


O3 void ethernet_dispatcher(netif_t* iface, u8* frame, u32 len)
{
    /*
    * gestione a livello ethernet
    * dei pacchetti in transito.
    * in base al protocollo,
    * viene mandato alla funzione dedicata
    * a quel protocollo
    */
    if (len < 14)
        return;

    struct ethernet_frame* eth = (void*) frame;
    switch (htons_16b(eth->ethertype)) {
        case PROTOCOL_ARP:
            arp_handle(iface, eth->payload, len - 14);
            break;
        case PROTOCOL_IPV4:
            ipv4_dispatcher(iface, eth->payload, len - 14);
            break;
        default:
            break; // unknow
    }
}


O3 void ethernet_recv()
{
    u8 frame[1600];

    for (u32 i = 0; i < act_num_netif; i++) {
        i32 len;
        while ((len = vrecv_nic(netifs[i].nic, frame, sizeof(frame))) > 0)
            ethernet_dispatcher(&netifs[i], frame, len);
    }
}
