
#include "utilities/net/ethernet/ethernet.h"
#include "utilities/net/ethernet/arp/arp.h"
#include "utilities/net/ethernet/arp/rarp.h"
#include "utilities/idt/body_int/master/pit.h"
#include "utilities/conversion/conversion.h"
#include "utilities/stdlib/stdlib.h"
#include "utilities/string/string.h"
#include "utilities/dict/dict.h"
#include "utilities/net/net.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione protocollo ARP/RARP");


extern i32 kprintf(const char* fmt, ...);


/*
* ==== modulo per protocollo ARP/RARP ====
*
* init_arp_table_cache()
* - inizializza il dict che contiene le chiavi.
*   I protocolli ARP/RARP prima di chiedere in rete
*   guardano questa tabella
*   (u32*) <ip>: (u8*) <mac> | last_seen
* - per visualizzare il contenuto della tabella
*   usare karp_view_table() per debug
*
* Per inviare (ipv4_send chiama arp_resolve):
*
*   arp_resolve()       cache, altrimenti arp_send() + arp_recv() fino a 3 volte
*         |
*   arp_send()   arp_send_reply()   rarp_send()
*          \            |            /
*           arp_send_packet()  -> layer 2
*                 |
*           ethernet_send()    -> layer 2
*                 |
*            vsend_nic()       -> driver
*
*
* Per ricevere (chi aspetta legge la rete e poi guarda la cache):
*
*   arp_recv()          ogni giro ethernet_recv() + cache, al massimo 1 secondo
*         |
*   ethernet_recv()     legge i frame di tutte le nic   -> layer 2
*         |
*   ethernet_dispatcher()   sceglie in base all'ethertype
*         |
*   arp_handle()        salva in cache, risponde alle request per il nostro ip
*/


dict_t* arp_table_cache;

// Linux permette 1 secondo di attesa per ogni request, fino al massimo 3 request
#define ARP_TIMEOUT_TICKS (1 * HZ)
#define NUM_ARP_TRY 3
#define ARP_TICKS_LIMIT_ENTRY (60 * HZ)


O3 void init_arp_table_cache()
{
    // ip to MAC
    arp_table_cache = dict_create(&DICT_KEY_IP, sizeof(u8[6]) + sizeof(u32));
}


O3 void check_arp_cache_status(void)
{
    // il pit alza il flag ogni 60 secondi
    // negli altri giri non c'e' niente da fare
    if (!entry_dict_arp_flag)
        return;

    entry_dict_arp_flag = 0;

    for (u32 idx = 0; idx < arp_table_cache->cap; idx++) {
        dict_slot_t* slot = &arp_table_cache->slots[idx];

        if (slot->status != DICT_STATUS_LOCK)
            continue;

        // dopo i 6 byte del mac c'e' il tick in cui l'abbiamo visto
        u32 last_seen;
        memcpy(&last_seen, slot->val + 6, 4);

        // eta' della voce (unsigned: giusta anche quando pit_ticks torna a 0)
        if (pit_ticks - last_seen >= ARP_TICKS_LIMIT_ENTRY)
            dict_del(arp_table_cache, slot->key);
    }
}


O3 void karp_view_table()
{
    // entry.key -> ip
    // entry.val -> char* <MAC> | last_seen
    kprintf(
        "\n\n"
        "\t+-------------------------------------------------------+\n"
        "\t|\t\t\t\t\t\tarp table\t\t\t\t\t\t|\n"
        "\t+-------+-----------------------+-----------------------+\n"
        "\t| NUM\t|\t\t\tIP\t\t\t| \t\tMAC\t\t\t\t|\n"
        "\t+-------+-----------------------+-----------------------+\n"
    );

    u32 entry_count = 0;
    for (u32 i = 0; i < arp_table_cache->cap; i++) {
        dict_slot_t entry = arp_table_cache->slots[i];

        if (entry.status == DICT_STATUS_FREE || entry.status == DICT_STATUS_DEL)
            continue;

        entry_count++;
        i32 fourth = entry.key[0];
        i32 third = entry.key[1];
        i32 second = entry.key[2];
        i32 first = entry.key[3];

        kprintf(
            "\t| %d\t\t|\t\t%d.%d.%d.%d\t\t|\t",
            entry_count, first, second,
            third, fourth
        );

        i32 sixth = entry.val[5];
        i32 fifth = entry.val[4];
        fourth = entry.val[3];
        third = entry.val[2];
        second = entry.val[1];
        first = entry.val[0];

        kprintf(
            " %x:%x:%x:%x:%x:%x\t\t|\n",
            first, second,
            third, fourth,
            fifth, sixth
        );
    }
    kprintf("\t+-------+-----------------------+-----------------------+\n");
}


O3 void arp_cache_set(u32 ip, u8* mac)
{
    // valore nel dict: mac (6 byte) + timestamp
    u8 val[6 + 4];
    u32 now = pit_ticks;

    memcpy(val, mac, 6);
    memcpy(val + 6, &now, 4);
    dict_set(arp_table_cache, &ip, val);
}


O3 i32 arp_cache_get(u32 ip, u8* mac_out)
{
    // 1 se l'ip e' in cache (mac copiato in mac_out), 0 altrimenti
    u8* val = dict_get(arp_table_cache, &ip);
    if (!val)
        return 0;

    memcpy(mac_out, val, 6);
    return 1;
}


O3 i32 arp_send_packet(netif_t* iface, u16 ethertype, u16 oper,
                    u8* dst, u8* tha, u32 tpa)
{
    // pacchetto comune ad arp e rarp: cambiano ethertype, oper, dst, tha e tpa
    struct pci_device* nic = iface->nic;
    struct arp_packet arp = {0};

    arp.htype = htons_16b(1);
    arp.ptype = htons_16b(0x0800);
    arp.hlen  = 6;
    arp.plen  = 4;
    arp.oper  = htons_16b(oper);

    memcpy(arp.sha, ((net_ops_t*) nic->priv_methods)->get_mac_addr_dev(nic), 6);
    // con spa = 0 e' una probe (rfc 5227): chi la riceve non salva il nostro mac
    arp.spa = htons_32b(iface->ip);

    memcpy(arp.tha, tha, 6);
    arp.tpa = htons_32b(tpa);

    return ethernet_send(iface, dst, ethertype, &arp, sizeof(arp));
}


O3 struct arp_packet* arp_recv_packet(struct pci_device* nic, u8* buffer,
                                u32 size, u16 ethertype, u16 oper)
{
    // legge un frame: NULL se non e' del protocollo o dell'oper attesi
    i32 len = vrecv_nic(nic, buffer, size);
    if (len < (i32) (sizeof(struct ethernet_frame) + sizeof(struct arp_packet)))
        return NULL;

    struct ethernet_frame* eth = (struct ethernet_frame*) buffer;
    if (htons_16b(eth->ethertype) != ethertype)
        return NULL;

    struct arp_packet* arp = (struct arp_packet*) eth->payload;
    if (htons_16b(arp->oper) != oper)
        return NULL;

    return arp;
}


O3 i32 arp_send(netif_t* iface, u32 target_ip)
{
    // request in broadcast: "chi ha target_ip?" (tha ancora sconosciuto)
    return arp_send_packet(
        iface, ARP_PROTOCOL, ARP_REQUEST,
        (u8[]){0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, (u8[6]){0}, target_ip
    );
}


O3 i32 arp_send_reply(netif_t* iface, u8* tha, u32 tpa)
{
    // reply solo a chi ha chiesto (unicast): "il nostro ip e' a questo mac"
    return arp_send_packet(iface, ARP_PROTOCOL, ARP_REPLY, tha, tha, tpa);
}


void arp_handle(netif_t* iface, u8* data, u32 len)
{
    if (len < sizeof(struct arp_packet))
        return;

    struct arp_packet* arp = (struct arp_packet*) data;

    // non e' il nostro ip quindi si scarta,
    // tuttavia ci prendiamo il mac e ip del src
    // che ha fatto la reply e lo inseriamo nella cache
    if (htons_32b(arp->tpa) != iface->ip || iface->ip == 0) {
        // oper e' big endian: va convertito prima del confronto
        if (htons_16b(arp->oper) != ARP_REPLY)
            return;

        u32 spa = htons_32b(arp->spa);
        if (spa != 0)
            arp_cache_set(spa, arp->sha);
        return;
    }

    u32 spa = htons_32b(arp->spa);
    if (spa != 0)
        arp_cache_set(spa, arp->sha);

    if (htons_16b(arp->oper) == ARP_REQUEST)
        arp_send_reply(iface, arp->sha, spa);
}


O3 i32 arp_recv(netif_t* iface, u8* mac_out, u32 target_ip)
{
    /*
    * la reply la salva in cache arp_handle (chiamata da ethernet_recv):
    * qui si legge la rete e si guarda la cache, per al massimo 1 secondo.
    * sottrazione unsigned: giusta anche quando pit_ticks torna a 0 (dopo 2^32 tick)
    */
    u32 start = pit_ticks;

    while (pit_ticks - start < ARP_TIMEOUT_TICKS) {
        ethernet_recv();
        if (arp_cache_get(target_ip, mac_out))
            return 1;
    }
    return -1;
}


O3 i32 arp_resolve(netif_t* iface, u32 target_ip, u8* mac_out)
{
    // ip -> mac: prima la cache, poi la rete (request + attesa) fino a 3 volte
    if (arp_cache_get(target_ip, mac_out))
        return 1;

    for (u8 idx = 0; idx < NUM_ARP_TRY; idx++) {
        if (arp_send(iface, target_ip) < 0)
            return -1;

        if (arp_recv(iface, mac_out, target_ip) == 1)
            return 1;
    }
    return -1;
}


O3 i32 rarp_send(netif_t* iface, u8* target_mac)
{
    // tha = il mac di cui si vuole l'ip
    return arp_send_packet(
        iface, RARP_PROTOCOL, RARP_REQUEST,
        (u8[]){0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, target_mac, 0
    );
}


O3 i32 rarp_recv(netif_t* iface, u32* ip_out, u8* target_mac)
{
    u8 buffer[1600];
    u32 start = pit_ticks;

    // recv non aspetta piu': si rilegge per al massimo 1 secondo
    while (pit_ticks - start < ARP_TIMEOUT_TICKS) {
        struct arp_packet* rarp = arp_recv_packet(
            iface->nic, buffer, sizeof(buffer), RARP_PROTOCOL, RARP_REPLY
        );

        // la risposta deve parlare di target_mac
        if (!rarp || memcmp(rarp->tha, target_mac, 6))
            continue;

        *ip_out = htons_32b(rarp->tpa);
        arp_cache_set(*ip_out, target_mac);
        return 1;
    }
    return -1;
}
