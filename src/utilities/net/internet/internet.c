#include "utilities/conversion/conversion.h"
#include "utilities/net/ethernet/ethernet.h"
#include "utilities/string/string.h"
#include "utilities/net/ethernet/arp/arp.h"
#include "utilities/net/internet/internet.h"
#include "utilities/net/internet/icmp/icmp.h"
#include "utilities/net/net.h"


/*
| Ethernet 14 B | IPv4 header 20 B | payload: ICMP / UDP / TCP |
                |        total_length (max 1500)               |
*/


typedef struct route {
    u32 net;    // rete di destinazione
    u32 mask;
    u32 gateway;
    netif_t* iface;
} route_t;


// tabella di routing: la riempiono ipv4_set_addr e ipv4_set_gateway, al massimo 2 righe per interfaccia
#define MAX_ROUTES (2 * MAX_NETIF)

route_t routes[MAX_ROUTES];
u32 num_routes = 0;


O3 void route_add(u32 net, u32 netmask, u32 gw, netif_t* iface)
{
    if (num_routes >= MAX_ROUTES)
        return;

    routes[num_routes++] = (route_t) {
        .net=net,
        .mask=netmask,
        .gateway=gw,
        .iface=iface
    };
}


O3 ainline void route_del(netif_t* iface, u8 via_gateway)
{
    /*
    * toglie la route di questa interfaccia: quella della rete locale (via_gateway = 0)
    * o quella 0.0.0.0/0 che passa dal gateway (via_gateway = 1).
    * le altre scalano di un posto, cosi' l'ordine di inserimento resta
    */
    u32 kept = 0;

    for (u32 i = 0; i < num_routes; i++) {
        route_t* r = &routes[i];

        if (r->iface == iface && (r->gateway != 0) == via_gateway)
            continue;

        routes[kept++] = *r;
    }

    num_routes = kept;
}


O3 netif_t* route_lookup(u32 dst, u32* next_hop)
{
    route_t* best = NULL;

    for (u32 i = 0; i < num_routes; i++) {
        route_t* r = &routes[i];
        if ((dst & r->mask) != r->net)
            continue;

        // vince la maschera piu' lunga: 0.0.0.0/0 solo se non c'e' altro
        if (!best || r->mask > best->mask)
            best = r;
    }

    if (!best)
        return NULL;

    *next_hop = best->gateway ? best->gateway : dst;
    return best->iface;
}


O3 i32 ipv4_set_addr(netif_t* iface, u32 ip, u32 mask)
{
    /*
    * ip e maschera dell'interfaccia, piu' la route della rete locale che ne dipende.
    * ip = 0 toglie l'indirizzo
    */
    if (!iface)
        return -EINVARG;

    iface->ip = ip;
    iface->mask = mask;

    route_del(iface, 0);
    if (ip)
        route_add(ip & mask, mask, 0, iface);

    // il vecchio gateway non e' piu' nella rete: si toglie anche la sua route
    if (iface->gateway && (iface->gateway & mask) != (ip & mask))
        ipv4_set_gateway(iface, 0);

    return 0;
}


O3 i32 ipv4_set_gateway(netif_t* iface, u32 gateway)
{
    /*
    * route 0.0.0.0/0 di questa interfaccia: ci passa tutto quello che non e' in una rete locale.
    * gateway = 0 la toglie
    */
    if (!iface)
        return -EINVARG;

    // il gateway si raggiunge direttamente, quindi deve stare nella rete dell'interfaccia
    if (gateway && (gateway & iface->mask) != (iface->ip & iface->mask))
        return -EINVARG;

    iface->gateway = gateway;

    route_del(iface, 1);
    if (gateway)
        route_add(0, 0, gateway, iface);

    return 0;
}


O3 u16 ip_checksum16(const void* data, u32 len)
{
    const u16* p = (const u16*) data;
    u32 sum = 0;

    while (len > 1) {
        sum += *p++;
        len -= 2;
    }

    if (len) {
        u16 last = 0;
        *(u8*)&last = *(const u8*) p;
        sum += last;
    }

    // fold
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);

    return (u16) ~sum;
}


O3 void ipv4_dispatcher(netif_t* iface, u8* data, u32 len)
{
    ipv4_header_t* hdr = (void*) data;

    if (len < 20 || (hdr->ver_ihl >> 4) != 4)
        return;

    u32 ihl = (hdr->ver_ihl & 0x0F) * 4;
    u32 tot = htons_16b(hdr->total_length);

    // tot > len: pacchetto tagliato. tot < len: padding ethernet, si ignora
    if (ihl < 20 || tot < ihl || tot > len)
        return;

    if (ip_checksum16(data, ihl) != 0)
        return;

    u32 dst = htons_32b(hdr->dst);
    if (dst != iface->ip)
        return;

    u32 src = htons_32b(hdr->src);
    u8* payload = data + ihl;
    u32 payload_len = tot - ihl;

    switch (hdr->protocol) {
        case PROTOCOL_ICMP:
            icmp_recv(iface, src, payload, payload_len);
            break;
        case PROTOCOL_TCP:
            break;
        case PROTOCOL_UDP:
            break;
        default:
            break;
    }
}


O3 ainline netif_t* netif_find_by_ip(u32 ip)
{
    // l'interfaccia che ha questo ip, NULL se l'ip non e' nostro
    for (u32 i = 0; i < act_num_netif; i++)
        if (ip && netifs[i].ip == ip)
            return &netifs[i];

    return NULL;
}


O3 i32 ipv4_send(u32 dst, u8 protocol, void* payload, u16 payload_len)
{
    if (payload_len > 1480)
        return -1;

    // interfaccia e prossimo salto (dst o gateway) li sceglie la tabella di routing
    netif_t* iface = netif_find_by_ip(dst);
    u8 local = iface != NULL;

    u8 mac[6];
    
    if (!local) {
        u32 next_hop;
        iface = route_lookup(dst, &next_hop);
        if (!iface)
            return -1;

        if (arp_resolve(iface, next_hop, mac) != 1)
            return -1;
    }

    void* container_ip = kmalloc(20 + payload_len);
    if (!container_ip)
        return -1;

    static u16 ip_id = 0;
    ipv4_header_t header = {
        .ver_ihl=0x45,      // versione 4, ihl 5 (5 * 4 = 20 byte)
        .tos=0,
        .total_length=htons_16b(payload_len + 20),
        .identification=htons_16b(ip_id++),
        .src=htons_32b(iface->ip),
        .dst=htons_32b(dst),
        .ttl=64,
        .protocol=protocol,
        .header_checksum=0
    };

    // il checksum si calcola sull'header gia' scritto, con il campo a 0
    header.header_checksum = ip_checksum16(&header, sizeof(header));

    memcpy(container_ip, &header, sizeof(header));
    memcpy(container_ip + 20, payload, payload_len);

    i32 res = 0;
    if (local) {
        ipv4_dispatcher(
            iface, container_ip, 20 + payload_len
        );
    } else {
        res = ethernet_send(
            iface, (u8*) mac, PROTOCOL_IPV4, container_ip, 20 + payload_len
        );
    }

    kfree(container_ip);
    return res;
}
