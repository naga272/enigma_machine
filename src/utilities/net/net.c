#include "utilities/net/net.h"
#include "utilities/net/drivers/rtl8139.h"
#include "utilities/net/drivers/e1000.h"
#include "utilities/conversion/conversion.h"
#include "utilities/fs/file.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION(
    "driver manager che si occupa di instradare "
    "ai driver corretti dei nic i pacchetti"
);


/*
* ==== modulo per il LIVELLO 1 TCP/IP (FISICO) ====
* questo file ha il compito di instradare al driver corretto della scheda di rete
* i dati.
* Questo modulo quindi, consente di trattare nic diversi allo stesso modo.
* es:
*
*            vsend_nic()
*            /    |    \
*           /     |     \
*   rtl8139.c     |      driver_2.c
*                 |
*              e1000.c
*
* ogni driver ha il suo send() perche' i nic potrebbero funzionare in modi diversi
*/


/* Steps:
*
*   PCI Scan    (fatto: utilities/pci/pci.c)
*      v
*   pci_dev_list_t* nics    (fatto: utilities/pci/pci.c)
*      v
*     MAC   (fatto: utilities/net/drivers/<driver_dev>.c)
*      v
*     reset     (fatto: utilities/net/net.c)
*      v
*    RX buffer  (fatto: utilities/net/net.c)
*      v
*    Enable RX/TX   (fatto: utilities/net/net.c)
*      v
*   Ethernet frame send/receive (fatto: utilities/net/ethernet/ethernet.c)
*      v
*     ARP   (fatto: utilities/net/ethernet/arp/arp.c)
*      v
*     IP
*      v
*    UDP/TCP
*      v
*     (:D)
*/
extern i32 kprintf(const char* fmt, ...);


extern pci_dev_list_t* nics;
extern void print_hex(size_t);


netif_t netifs[MAX_NETIF];
u32 act_num_netif = 0;


O3 ainline void netif_add(struct pci_device* nic)
{
    if (act_num_netif >= MAX_NETIF) {
        kprintf("error! reached max num of network interface!\n");
        return;
    }
    netifs[act_num_netif] = (netif_t) {
        .nic=nic,
        .ip=0,
        .mask=0,
        .gateway=0
    };

    act_num_netif++;
}


O3 i32 vrecv_nic(struct pci_device* nic, void* data, u32 len)
{
    return ((net_ops_t*) nic->priv_methods)->recv(nic, data, len);
}


O3 i32 vsend_nic(struct pci_device* nic, void* data, u32 len) 
{
    // virtual send (binding al send del driver specifico)
    return ((net_ops_t*) nic->priv_methods)->send(nic, data, len);
}


O3 ainline u32 pci_read32(u8 bus, u8 slot, u8 func, u8 offset)
{
    u32 address;

    address = (u32) (1 << 31)         |
        ((u32) bus  << 16)            |
        ((u32) slot << 11)            |
        ((u32) func << 8)             |
        ((u32) (offset & 0xFC));

    outl(CONFIG_ADDRESS, address);
    return insl(CONFIG_DATA);
}


O3 ainline void init_nic_driver(struct pci_device* nic)
{
    /*
    * Ogni nic ha il suo modo per funzionare,
    * quindi faccio una serie di if per "mapparli" con il loro driver.
    * @nic->priv: contiene informazioni del device nello specifico
    * @nic->priv_methods: ptr a tutti i metodi disponibile per quel device.
    *
    * Sono ptr a funzione che puntano direttamente alle funzioni di un driver.
    * Il "mapping" avviene in "init_<nome_device>" del driver
    **/
    // in gnu99 dopo un'etichetta non puo' venire una dichiarazione
    net_ops_t* methods_nic;

    if (!nic)
        return;

    if (IS_RTL8139_CHIP(nic)) {
        init_rtl8139(nic);
        goto out;
    }

    if (IS_E1000_CHIP(nic)) {
        init_e1000(nic);
        goto out;
    }
    // else if () {
    //      ...
    //      goto out;
    // }
    // etc...

    return;
out:
    // il driver ha appena riempito priv_methods in init_<nome_device>
    methods_nic = (net_ops_t*) nic->priv_methods;
    methods_nic->reset(nic);
    methods_nic->init_rx_buffer(nic);
    methods_nic->init_tx_buffer(nic);
    methods_nic->power_on(nic);
    netif_add(nic);
}


/*
* ==== configurazione ip delle schede (net.con) ====
* il file sta sul disco fat accanto a config.con (lo copia il Makefile).
* una riga per scheda, riconosciuta dal mac:
*
*   # mac              ip/prefisso    gateway
*   52:54:00:12:34:56  10.0.2.15/24   10.0.2.2
*
* il gateway puo' mancare o valere "-". righe vuote e commenti (#) si saltano
*/
#ifndef NET_CONF_PATH
#define NET_CONF_PATH "0:/net.con"
#else
#pragma "error, macro NET_CONF_PATH already declared, trigger in net.c"
#endif

// fat16_read si legge un settore, oltre la fine ci sono zeri
#define NET_CONF_MAX 512


O3 ainline u8 conf_is_space(char c)
{
    // anche '\r': il file puo' avere le righe in crlf
    return c == ' ' || c == '\t' || c == '\r';
}


O3 ainline const char* conf_skip_spaces(const char* s)
{
    while (conf_is_space(*s))
        s++;
    return s;
}


O3 ainline i32 conf_hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}


O3 ainline i32 conf_parse_dec(const char** s, u32 max, u32* out)
{
    // numero decimale fra 0 e max, almeno una cifra
    const char* p = *s;
    u32 val = 0;

    if (*p < '0' || *p > '9')
        return -EINVARG;

    while (*p >= '0' && *p <= '9') {
        val = val * 10 + (u32) (*p - '0');
        if (val > max)
            return -EINVARG;
        p++;
    }

    *out = val;
    *s = p;
    return 0;
}


O3 ainline i32 conf_parse_ipv4(const char** s, u32* ip)
{
    // "10.0.2.15": stesso ordine di IP4(), il primo ottetto nei bit alti
    u32 val = 0;

    for (u8 i = 0; i < 4; i++) {
        u32 octet;

        if (i > 0) {
            if (**s != '.')
                return -EINVARG;
            (*s)++;
        }

        if (conf_parse_dec(s, 255, &octet) < 0)
            return -EINVARG;

        val = (val << 8) | octet;
    }

    *ip = val;
    return 0;
}


O3 ainline i32 conf_parse_mac(const char** s, u8* mac)
{
    // "52:54:00:12:34:56": 6 byte da due cifre esadecimali separati da ':'
    const char* p = *s;

    for (u8 i = 0; i < 6; i++) {
        if (i > 0) {
            if (*p != ':')
                return -EINVARG;
            p++;
        }

        i32 hi = conf_hex_digit(p[0]);
        if (hi < 0)
            return -EINVARG;

        i32 lo = conf_hex_digit(p[1]);
        if (lo < 0)
            return -EINVARG;

        mac[i] = (u8) ((hi << 4) | lo);
        p += 2;
    }

    *s = p;
    return 0;
}


O3 ainline i32 conf_parse_line(const char* s, u8* mac, u32* ip, u32* mask, u32* gw)
{
    // mac  ip/prefisso  [gateway | -]  [# commento]
    u32 prefix;

    s = conf_skip_spaces(s);
    if (conf_parse_mac(&s, mac) < 0 || !conf_is_space(*s))
        return -EINVARG;

    s = conf_skip_spaces(s);
    if (conf_parse_ipv4(&s, ip) < 0 || *s != '/')
        return -EINVARG;

    s++;
    if (conf_parse_dec(&s, 32, &prefix) < 0)
        return -EINVARG;

    *mask = prefix_to_mask((u8) prefix);
    *gw = 0;

    s = conf_skip_spaces(s);
    if (*s == '-')
        s++;
    else if (*s != '\0' && *s != '#' && conf_parse_ipv4(&s, gw) < 0)
        return -EINVARG;

    // in fondo alla riga solo spazi o un commento
    s = conf_skip_spaces(s);
    if (*s != '\0' && *s != '#')
        return -EINVARG;

    // il gateway si raggiunge direttamente: deve stare nella rete della scheda
    if (*gw && (*gw & *mask) != (*ip & *mask))
        return -EINVARG;

    return 0;
}


O3 ainline netif_t* netif_find_by_mac(const u8* mac)
{
    for (u32 i = 0; i < act_num_netif; i++) {
        struct pci_device* nic = netifs[i].nic;
        u8* nic_mac = ((net_ops_t*) nic->priv_methods)->get_mac_addr_dev(nic);

        u8 same = 0;
        while (same < 6 && nic_mac[same] == mac[same])
            same++;

        if (same == 6)
            return &netifs[i];
    }

    return NULL;
}


O3 void netif_load_config(const char* path)
{
    /*
    * legge net.con e configura ip, maschera e gateway delle schede presenti.
    * le righe sbagliate si saltano con un avviso, le schede che non compaiono restano senza ip
    */
    char buf[NET_CONF_MAX + 1];

    for (u32 i = 0; i <= NET_CONF_MAX; i++)
        buf[i] = '\0';

    i32 fd = fopen(path, "r");
    if (!fd) {
        kprintf("net: %s non trovato, le schede restano senza ip\n", path);
        return;
    }

    if (fread(buf, NET_CONF_MAX, 1, fd) < 0) {
        kprintf("net: errore di lettura di %s\n", path);
        return;
    }

    char* line = buf;
    u32 line_no = 0;

    while (*line) {
        // la riga finisce al primo '\n', che diventa '\0'
        char* end = line;
        while (*end && *end != '\n')
            end++;

        char* next = *end ? end + 1 : end;
        *end = '\0';
        line_no++;

        const char* p = conf_skip_spaces(line);
        line = next;

        // riga vuota o commento
        if (*p == '\0' || *p == '#')
            continue;

        u8 mac[6];
        u32 ip, mask, gw;

        if (conf_parse_line(p, mac, &ip, &mask, &gw) < 0) {
            kprintf("net: %s riga %i non valida, saltata\n", path, line_no);
            continue;
        }

        netif_t* iface = netif_find_by_mac(mac);
        if (!iface) {
            kprintf("net: %s riga %i, nessuna scheda con questo mac\n", path, line_no);
            continue;
        }

        ipv4_set_addr(iface, ip, mask);
        ipv4_set_gateway(iface, gw);
    }

    for (u32 i = 0; i < act_num_netif; i++)
        if (!netifs[i].ip)
            kprintf("net: la scheda %i non compare in %s, resta senza ip\n", i + 1, path);
}


O3 void init_scheda_rete()
{
    /*
    * nb: questa funzione e' dipendente da disk_search_and_init()
    * a causa di netif_load_config 
    */

    if (!nics)
        return;

    for (size_t idx = 0; idx != nics->tot_num_device; idx++)
        init_nic_driver(&nics->dev[idx]);

    netif_load_config(NET_CONF_PATH);
}
