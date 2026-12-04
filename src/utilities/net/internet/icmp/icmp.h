#ifndef ICMP_H
#define ICMP_H

#include "config.h"
#include "utilities/conversion/conversion.h"
#include "utilities/net/internet/internet.h"
#include "utilities/shell/ping/ping.h"


// type usati (rfc 792), per entrambi code = 0
#define ICMP_ECHO_REPLY     0
#define ICMP_ECHO_REQUEST   8


typedef struct icmp_header {
    u8 type;
    u8 code;
    u16 checksum;
    u16 id;
    u16 sequence;
} __attribute__((packed)) icmp_header_t;


// netif_t e' definita in net.h, che include internet.h (e quindi questo file) prima di definirla
struct netif;

// messaggio icmp gia' tolto dall'header ip: src in ordine host, len = byte icmp (header + dati)
void icmp_recv(struct netif* iface, u32 src, u8* data, u32 len);
extern void icmp_recv(struct netif* iface, u32 src, u8* data, u32 len);

// id e seq in ordine host, data/len = dati dopo gli 8 byte di header. ritorna quello di ipv4_send
i32 icmp_send(u32 dst, u8 type, u8 code, u16 id, u16 seq, const void* data, u16 len);
extern i32 icmp_send(u32 dst, u8 type, u8 code, u16 id, u16 seq, const void* data, u16 len);

#endif