
#ifndef INTERNET_H
#define INTERNET_H

#include "config.h"
#include "utilities/pci/pci.h"


#define IPV4 0x0800
#define ICMP 1
#define TCP 6
#define UDP 17


/* ipvx_header (len di 20 Bytes)
*
* +---------------------------------------------------------------------------------------------------------------------------------------------+
* |                                                                ipvx_header                                                                  |
* +---------------------------------------------------------------------------------------------------------------------------------------------+
* |      ver_ihl (1 byte)          | TOS | total_length | Identification |        flags_fragoff         | TTL | Protocol | Checksum | src | dst |
* | Version(4 bit)  | IHL (4 bit)  | 1 B |    2 B       |  2 B           | flags (2 bit) | off (14 bit) | 1 B | 1 B      |  2 B     | 4 B | 4 B |
* +---------------------------------------------------------------------------------------------------------------------------------------------+
*
* @ver_ihl:
*    si divide in:
*        - Version (4 bit alti): se ipv4 deve avere valore 4, se ipv6 deve avere valore 6
*        - IHL (4 bit bassi): l'header ip non ha size fissa, potrebbe essere 20 + n Byte.
*            Viene quindi usato questo per dire quanto e' grande l'header:
*               "0x45" -> 5 x 4 = 20 byte di header
*            NB: le opzioni di source routing (LSRR/SSRR) vengono quasi sempre
*                scartate a causa:
*                - Spoofing:
*                 src e' un campo che scrive chi manda, se attaccante A scrive src = host T,
*                 l'host V manda la risposta a T, non ad A.
*                 A nell'header potrebbe aggiungere: la risposta passala ad A, passando da V->A->T.
*                 Quando A la apre, legge la risposta senza inoltrarla a T, quindi T non sa nulla.
*                 Veniva fatto negli anni 80-90 con servizi come rsh, in cui A riusciva a entrava in V
*                 senza password perche' rsh leggeva solo dst
*                - Aggiramento firewall:
*                 Rende raggiungibile dall'esterno macchine che non dovrebbero essere raggiunte
*                 A dice al firewall di consegnare il pacchetto a T (host interno raggiungibile) e
*                 dentro il pacchetto che viene letto da T dice a T di mandare a V
*                 (sono entrambe nella stessa LAN e possono comunicare).
*
* @tos: (type of service) dice ai router come trattare il pacchetto:
*         |  DSCP  | ECN |
* size:   |   6    |  2  | = 8 bit
*
*   DSCP: priorita' traffico
*        0 traffico normale
*        46 per traffico che non deve aspettare (chiamate VoIp)
*   ECN: segnala la congestion:
*        00 -> mittente non supporta ECN
*        10 -> mittente supporta ECN
*        01 -> segnala al router che se e' congestionato,
*              al posto di scartare il pacchetti segnalalo
*              cosi' capisce se deve rallentare
*        11 -> segnale congestione (stesso di 01, per il router e' indifferente)
*
* @total_length: lunghezza totale del pacchetto ip
* @identification: numero identificativo pacchetto
* @flags_fragoff:
*  - bit 0: riservato
*  - bit 1: DF (don't fragment, i pacchetti non vengono spezzati)
*  - bit 2: MF (more framgment, vale 1 sui frammenti tranne per l'ultimo)
*  - bit 3-15: fragment offset
* @ttl: time to live 
*  - TTL = 1:  tu -> R1                 R1 risponde "Time Exceeded"  -> hop 1 = R1
*  - TTL = 2:  tu -> R1 -> R2           R2 risponde "Time Exceeded"  -> hop 2 = R2
*  - TTL = 3:  tu -> R1 -> R2 -> V      V risponde normalmente       -> arrivato
* @protocol: byte che dice cosa e' presente nel payload
* @header_checksum: 
* @src: 
* @dst: 
*/


#define IPV4_FLAG_DF 0x4000 // Don't Fragment 
#define IPV4_FLAG_MF 0x2000 // More Fragments 
#define IPV4_FRAG_OFF_MASK 0x1FFF


#define PROTOCOL_ICMP 0x01
#define PROTOCOL_TCP 0x06
#define PROTOCOL_UDP 0x11


typedef struct ipv4_header { 
    u8 ver_ihl;
    u8 tos;
    u16 total_length; 
    u16 identification;
    u16 flags_fragoff; 
    u8 ttl;
    u8 protocol;
    u16 header_checksum;
    u32 src; 
    u32 dst;
} __attribute__((packed)) ipv4_header_t;


// netif_t e' definita in net.h, che include questo file prima di definirla
struct netif;

void route_add(u32 net, u32 netmask, u32 gw, struct netif* iface);
extern void route_add(u32 net, u32 netmask, u32 gw, struct netif* iface);

// cambia ip e mask e riscrive la route della rete locale. 0 o -EINVARG
i32 ipv4_set_addr(struct netif* iface, u32 ip, u32 mask);
extern i32 ipv4_set_addr(struct netif* iface, u32 ip, u32 mask);

// sostituisce la route 0.0.0.0/0 di questa interfaccia. -EINVARG se gw e' fuori dalla rete
i32 ipv4_set_gateway(struct netif* iface, u32 gw);
extern i32 ipv4_set_gateway(struct netif* iface, u32 gw);

i32 ipv4_send(u32 dst, u8 protocol, void* payload, u16 payload_len);
extern i32 ipv4_send(u32 dst, u8 protocol, void* payload, u16 payload_len);

void ipv4_dispatcher(struct netif* iface, u8* data, u32 len);
extern void ipv4_dispatcher(struct netif* iface, u8* data, u32 len);

u16 ip_checksum16(const void* data, u32 len);
extern u16 ip_checksum16(const void* data, u32 len);

#endif
