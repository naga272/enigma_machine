#include "utilities/memory/heap/malloc.h"
#include "utilities/string/string.h"
#include "utilities/net/internet/internet.h"
#include "utilities/net/net.h"
#include "utilities/net/internet/icmp/icmp.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("protocollo icmp: echo request e reply");


/*
* | Ethernet 14 B | IPv4 header 20 B | ICMP header 8 B | dati |
*                                    |   checksum su tutto questo  |
*
* il checksum icmp copre header + dati (quello ip solo l'header ip)
*/


i32 icmp_send(
    u32 dst, u8 type, u8 code, u16 id,
    u16 seq, const void* data, u16 len)
{
    u32 total = sizeof(icmp_header_t) + len;

    // stesso limite di ipv4_send: 1500 - 20 di header ip
    if (total > 1480)
        return -1;

    u8* pkt = kmalloc(total);
    if (!pkt)
        return -1;

    icmp_header_t* hdr = (icmp_header_t*) pkt;
    hdr->type = type;
    hdr->code = code;
    hdr->checksum = 0;
    hdr->id = htons_16b(id);
    hdr->sequence = htons_16b(seq);

    if (len)
        memcpy(pkt + sizeof(icmp_header_t), (void*) data, len);

    // calcolato con il campo a 0, poi scritto cosi' com'e'
    hdr->checksum = ip_checksum16(pkt, total);

    i32 res = ipv4_send(dst, PROTOCOL_ICMP, pkt, total);

    kfree(pkt);
    return res;
}


void icmp_recv(netif_t* iface, u32 src, u8* data, u32 len)
{
    if (len < sizeof(icmp_header_t))
        return;

    // sul messaggio intero, checksum compreso: 0 se e' arrivato integro
    if (ip_checksum16(data, len) != 0)
        return;

    icmp_header_t* hdr = (icmp_header_t*) data;
    u16 id = htons_16b(hdr->id);
    u16 seq = htons_16b(hdr->sequence);

    switch (hdr->type) {
        case ICMP_ECHO_REQUEST:
            // si risponde con gli stessi id, seq e dati
            if (hdr->code == 0)
                icmp_send(
                    src, ICMP_ECHO_REPLY, 0, id, seq,
                    data + sizeof(icmp_header_t), len - sizeof(icmp_header_t)
                );
            break;

        case ICMP_ECHO_REPLY:
            ping_reply(src, id, seq);
            break;

        default:
            break;
    }
}
