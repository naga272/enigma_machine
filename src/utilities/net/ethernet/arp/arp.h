#ifndef ARP_H
#define ARP_H


#define ARP_PROTOCOL 0x0806
#define ARP_REQUEST   1
#define ARP_REPLY     2


struct arp_packet {
    u16 htype;   // Ethernet = 1
    u16 ptype;   // IPv4 = 0x0800
    u8  hlen;    // MAC = 6
    u8  plen;    // IPv4 = 4
    u16 oper;    // 1 = request, 2 = reply

    u8  sha[6];  // sender MAC
    u32 spa;     // sender IP

    u8  tha[6];  // target MAC (0 in request)
    u32 tpa;     // target IP
} __attribute__((packed));


typedef struct arp_cache_entry {
    u32 ip; // host byte order
    u8 mac[6];
    u32 last_seen_ticks;
    u8 valid;
} arp_cache_entry_t;

// netif_t e' definita in net.h, che include questo file prima di definirla
struct netif;

u32 ip_to_u32(u8 a, u8 b, u8 c, u8 d);
extern u32 ip_to_u32(u8 a, u8 b, u8 c, u8 d);

void init_arp_table_cache(void);
extern void init_arp_table_cache(void);

void check_arp_cache_status(void);
extern void check_arp_cache_status(void);

void karp_view_table(void);
extern void karp_view_table(void);

i32 arp_send(struct netif* iface, u32 target_ip);
extern i32 arp_send(struct netif* iface, u32 target_ip);

i32 arp_recv(struct netif* iface, u8* mac_out, u32 target_ip);
extern i32 arp_recv(struct netif* iface, u8* mac_out, u32 target_ip);

i32 arp_resolve(struct netif* iface, u32 target_ip, u8* mac_out);
extern i32 arp_resolve(struct netif* iface, u32 target_ip, u8* mac_out);

void arp_handle(struct netif* iface, u8* data, u32 len);
extern void arp_handle(struct netif* iface, u8* data, u32 len);

i32 rarp_send(struct netif* iface, u8* target_mac);
extern i32 rarp_send(struct netif* iface, u8* target_mac);

i32 rarp_recv(struct netif* iface, u32* ip_out, u8* target_mac);
extern i32 rarp_recv(struct netif* iface, u32* ip_out, u8* target_mac);

extern u32 mask;
extern u32 my_ip;
extern u32 gateway;

#endif