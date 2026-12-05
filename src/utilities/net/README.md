# Kernel network

### Indice

- [Descrizione](#descrizione)
- [Requirements (minimo)](#requirements-minimo)
- [Architettura rete (protocolli implementati)](#architettura-rete-protocolli-implementati)
- [Architettura tcp/ip (protocolli implementati)](#architettura-tcpip-protocolli-implementati)
- [1. Livello Fisico](#1-livello-fisico)
  - [Come collegare i driver alla struct pci_device](#come-collegare-i-driver-alla-struct-pci_device)
  - [vsend e vrecv](#vsend-e-vrecv)
  - [riassunto](#riassunto)
- [2. Livello Ethernet](#2-livello-ethernet)
  - [Architettura](#architettura)
  - [netif e configurazione (net.con)](#netif-e-configurazione-netcon)
  - [Come funzionano i pacchetti a livello ethernet](#come-funzionano-i-pacchetti-a-livello-ethernet)
  - [Ricezione dei frame](#ricezione-dei-frame)
  - [ARP](#protocollo-arp)
    - [Cache ARP](#cache-arp)
    - [Risolvere un ip: arp_resolve()](#risolvere-un-ip-arp_resolve)
    - [Pacchetti ricevuti: arp_handle()](#pacchetti-ricevuti-arp_handle)
  - [RARP](#protocollo-rarp)
- [3. Livello Internet](#3-livello-internet)
  - [Schema del livello 3](#schema-del-livello-3)
  - [Header IPv4](#header-ipv4)
  - [Checksum](#checksum)
  - [Tabella di routing](#tabella-di-routing)
  - [Invio: ipv4_send()](#invio-ipv4_send)
  - [Ricezione: ipv4_dispatcher()](#ricezione-ipv4_dispatcher)
  - [Protocollo ICMP](#protocollo-icmp)
  - [Comando PING](#comando-ping)
  - [Limiti attuali](#limiti-attuali)
- [Link utili](#link-utili)
- [Author](#author)

### Descrizione

L'idea sostanziale in questo progetto e' di far comunicare due macchine enigmaOs in rete per lo scambio di messaggi crittografati. Appena arrivano all'altra macchina (avendo stessi rotori, riflettore, plugboard), ritraduce il messaggio crittografato e lo mostra a schermo

### Requirements (minimo)

- Inizializzato e configurato il pic (sia master che slave)
- Heap memory (algoritmo slab allocator, sconsiglio vivamente waterMarker)
- Paging memory (`virt addr` = `physical addr` per semplicita', bisogna fare la mappatura dei rx e tx buffer su indirizzi fisici.)
- Devi modificare il Makefile (l'esecuzione del comando di qemu) in questo modo:


```Makefile
run:
	sudo ~/qemu-src/build/qemu-system-x86_64 \
		-monitor unix:/tmp/qemu-mon.sock,server,nowait \
		-hda ~/tryk/enigma_machine/bin/os.bin \
		-rtc base=localtime \
		-netdev user,id=n1 \
		-netdev user,id=n2,net=10.0.3.0/24 \
		-device rtl8139,netdev=n1 \
		-device e1000,netdev=n2 \
		-object filter-dump,id=f1,netdev=n1,file=rtl8139.pcap \
		-object filter-dump,id=f2,netdev=n2,file=e1000.pcap \
		-vga std \
		-d guest_errors,unimp
```

## Architettura rete (protocolli implementati)

L'architettura finale del progetto è la seguente:

```txt
               internet
                  |
                Router
                  |
                switch
                  |
               PC Windows
                  |
                 WSL2
                  |
      +---segmento L2 virtuale----+
     /                             \
QEMU 1                               QEMU 2
rtl8139                              rtl8139
52:54:00:12:34:56                    52:54:00:12:34:58
10.0.2.15/24                         10.0.2.16/24
EnigmaOS 1   <----   TCP e    ---->  EnigmaOS 2
                cifratura enigma
```

## Architettura tcp/ip (protocolli implementati)

|  Layers     |         Descrizione         | Protocolli Implementati |
|-------------|-----------------------------|-------------------------|
| Application | servizi user                |                         |
| Transport   | Comunicazione tra processi  |                         |
| Internet    | Routing tra reti            |       ICMP, ipv4        |
| Data link   | Consegna locale             |       ARP, RARP         |
| Fisico      | Trasmissione (driver)       |     rtl8139, e1000      |

---

## 1. Livello Fisico

Ogni nic (network interface controller) ha un suo modo di funzionare.
Quindi bisogna creare un driver per ogni nic.

La mia idea è di collezionare dal pci tutte le schede di rete, identificarle (tramite id) e gestirle tramite un'unica interfaccia di chiamate.

```txt
             ...
              |
       virtual send(nic)
          /          \
     driver          driver
   nic rtl8139      nic e1000
```

Vantaggi di questo approccio:

- Tutte le schede di rete viste dai livelli superiori vengono trattate ugualmente (a prescindere dal produttore). Chi lavora a livello ethernet, internet, applicazione non gli serve conoscere in dettaglio i driver di ogni singola scheda di rete, tutto passa da vsend() e vrecv().

- La sequenza di avvio e' scritta una volta sola. L'ordine reset, buffer RX, buffer TX e accensione lo decide net.c per tutte le schede; il driver fornisce solo i passi specifici del chip.

- Gli strumenti sono generici: funzioni come ifconfig mostrano nome, produttore, MAC e IP di qualsiasi scheda con le stesse funzioni, senza conoscerne il modello.

Esempio pratico:

La `struct pci_device` è formata nel seguente modo:

```C

struct pci_bar {
    u64 addr;
    u8 type;   // 0 = MMIO, 1 = IO
    u8 is64;
};


struct pci_device {
    u16 bus;
    u8 slot;
    u8 func;
    
    u16 vendor;
    u16 device;

    void* priv;

    u8 class_code;
    u8 subclass;

    void* priv_methods;

    struct pci_bar bar[6];
};
```

La `struct pci_device` descrive l'hardware così come lo trova la scansione PCI: posizione sul bus, vendor, device, BAR e driver collegato.

Sono proprietà fisiche, e la struct è la stessa per qualunque dispositivo PCI, quindi nic, gpu, msc, ....

```c
O3 ainline void pci_memorize_device(struct pci_device *dev)
{
    /*
    *  classi:
    *      0x01 -> Mass Storage Controller
    *      0x02 -> Network Controller
    *      0x03 -> Display Controller
    *      0x06 -> Bridge Device
    */
    switch (dev->class_code) {
        case DEV_UNKNOW:
            break;  // dispositivo non riconosciuto
        case MASS_STOCS:
            massStocs = dynamic_insert_in_struct(massStocs, dev);
            break;
        case MASS_NICS:
            nics = dynamic_insert_in_struct(nics, dev);
            break;
        case MASS_GPUS:
            gpus = dynamic_insert_in_struct(gpus, dev);
            break;
        case MASS_BRCS:
            brcs = dynamic_insert_in_struct(brcs, dev);
            break;    
        default:
            return;
    }
}
```

Ogni lista di dispositivi è stata progettata per contenere i ptr a struct e il numero totale di dispositivi:

```C
// lista di ogni tipo di dispositivo trovato tramite il pci
struct virt_pci_dev {
    struct pci_device *dev;
    size_t tot_num_device;
};


/* pci controller device struct */
typedef struct virt_pci_dev pci_dev_list_t;

// liste dei device trovati, definite in pci.c
pci_dev_list_t* gpus;        // gpu
pci_dev_list_t* nics;        // network interface controller
pci_dev_list_t* massStocs;   // mass storage controller
pci_dev_list_t* brcs;        // bridge controller
```

In questa spiegazione ci occuperemo dell'architettura che sta dietro ai dispositivi dell'array `nics`.

all'avvio del kernel, viene chiamata la funzione `init_scheda_rete()` che per ogni dispositivo
di interfaccia di rete prova a identificarlo e a inizializzarlo usando il driver corretto tramite la funzione `init_nic_driver`:

```c

#define IS_RTL8139_CHIP(nic) (nic->vendor == 0x10EC && nic->device == 0x8139)
#define IS_E1000_CHIP(nic) (nic->vendor == 0x8086 && nic->device == 0x100E)


O3 ainline void init_nic_driver(struct pci_device* nic)
{
    if (IS_RTL8139_CHIP(nic)) {
        init_rtl8139(nic);
        goto out;
    }

    if (IS_E1000_CHIP(nic)) {
        init_e1000(nic);
        goto out;
    }

    // if (IS_<NIC>_CHIP(nic)) {
    //      init_<nic>(nic);
    //      goto out;
    // }
    // etc...

	// caso nic senza driver
    return;
out:
    // ...
}


O3 void init_scheda_rete()
{
    for (size_t idx = 0; idx != nics->tot_num_device; idx++)
        init_nic_driver(&nics->dev[idx]);
}
```

### Come collegare i driver alla struct pci_device

Nella `struct pci_device` sono presenti i campi `void* priv` e `void* priv_methods`:

- `void* priv`: è un puntatore che punta a una struct che contiene delle informazioni specifiche relative al nic. Per esempio per l'rtl8139 punta alla struct `rtl8139_dev_t`:

```c
#define RX_RING 8192
#define ALIGNMENT 16 
#define MAXETHFRM 1500
#define RX_BUFFER (RX_RING + ALIGNMENT + MAXETHFRM)
#define TX_BUFFER 2048

typedef struct rtl8139_device {
    u32 io_base;
    u8 mac[6];
    u32 cur_tx;
    u32 cur_rx;
    u8 tx_buffer[NUM_TX_DESC][TX_BUFFER] __attribute__((aligned(16)));
    u8 rx_buffer[RX_BUFFER] __attribute__((aligned(16)));
} rtl8139_dev_t;
```

Invece per nics di tipo e1000 punterà alla struct `e1000_dev_t`:
```c
typedef struct e1000_device {
    volatile u8* mmio;
    u8 mac[6];
    u32 cur_rx;
    u32 cur_tx;

    volatile e1000_rx_desc_t rx_desc[E1000_NUM_RX_DESC] __attribute__((aligned(16)));
    volatile e1000_tx_desc_t tx_desc[E1000_NUM_TX_DESC] __attribute__((aligned(16)));

    u8 rx_buffer[E1000_NUM_RX_DESC][E1000_BUFFER_SIZE] __attribute__((aligned(16)));
    u8 tx_buffer[E1000_NUM_TX_DESC][E1000_BUFFER_SIZE] __attribute__((aligned(16)));
} e1000_dev_t;
```

Per aggiungere o ottenere delle informazioni relative alle schede di rete si usa la `struct net_ops_t`:

```c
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
```

Nel pratico, si crea uno standard per ottenere informazioni riguardanti tutti i tipi di schede di rete, senza dover studiare nello specifico il funzionamento di ogni singolo chip.


Quindi, nel driver dell'rtl8139:
```c
O3 void init_rtl8139(struct pci_device* device)
{
    rtl8139_dev_t* rtl8139 = (rtl8139_dev_t*) kcalloc(sizeof(rtl8139_dev_t));
    net_ops_t* ops_rtl8139 = (net_ops_t*) kcalloc(sizeof(net_ops_t));

    if (!rtl8139)
        set_message_x_panic((uchar*) "alloc error struct rtl8139_dev_t");

    if (!ops_rtl8139)
        set_message_x_panic((uchar*) "alloc error struct ops_rtl8139");

    device->priv = (void*) rtl8139;

    rtl8139->io_base = (u32) device->bar[0].addr;
    rtl8139->cur_rx = 0;

    insert_mac_addr_in_struct(rtl8139);

    ops_rtl8139->get_name_dev = get_name_dev_rtl8139;
    ops_rtl8139->get_vendor_dev = get_vendor_dev_rtl8139;
    ops_rtl8139->get_mac_addr_dev = get_mac_addr_dev;
    ops_rtl8139->reset = reset_rtl8139;
    ops_rtl8139->power_on = power_on;
    ops_rtl8139->send = send_rtl8139;
    ops_rtl8139->recv = recv_rtl8139;
    ops_rtl8139->print_mac = print_mac;
    ops_rtl8139->init_rx_buffer = init_rx_buffer_rtl8139;
    ops_rtl8139->init_tx_buffer = init_tx_buffer_rtl8139;
    ops_rtl8139->get_bar0_dev = get_bar0_dev;

    device->priv_methods = (void*) ops_rtl8139;
}
```

e nel driver dell'e1000 sarà anche lì la stessa identica cosa:

```c
O3 void init_e1000(struct pci_device* device)
{
    e1000_dev_t* e1000 = (e1000_dev_t*) kcalloc(sizeof(e1000_dev_t));
    net_ops_t* ops_e1000 = (net_ops_t*) kcalloc(sizeof(net_ops_t));

    if (!e1000)
        set_message_x_panic((uchar*) "alloc error struct e1000_dev_t");

    if (!ops_e1000)
        set_message_x_panic((uchar*) "alloc error struct ops_e1000");

    device->priv = (void*) e1000;

    e1000->mmio = (volatile u8*) (u32) device->bar[0].addr;
    e1000->cur_rx = 0;
    e1000->cur_tx = 0;

    insert_mac_addr_in_struct_e1000(e1000);

    ops_e1000->get_name_dev = get_name_dev_e1000;
    ops_e1000->get_vendor_dev = get_vendor_dev_e1000;
    ops_e1000->get_mac_addr_dev = get_mac_addr_dev_e1000;
    ops_e1000->reset = reset_e1000;
    ops_e1000->power_on = power_on_e1000;
    ops_e1000->send = send_e1000;
    ops_e1000->recv = recv_e1000;
    ops_e1000->print_mac = print_mac_e1000;
    ops_e1000->init_rx_buffer = init_rx_buffer_e1000;
    ops_e1000->init_tx_buffer = init_tx_buffer_e1000;
    ops_e1000->get_bar0_dev = get_bar0_dev_e1000;

    device->priv_methods = (void*) ops_e1000;
}
```

In questo modo, nei livelli superiori possiamo ottenere le informazioni così:

```c
net_ops_t* methods_nic = (net_ops_t*) nic->priv_methods;
methods_nic->reset(nic);
methods_nic->init_rx_buffer(nic);
methods_nic->init_tx_buffer(nic);
methods_nic->power_on(nic);
```

### vsend e vrecv

La funzione vsend e vrecv sono dei wrapper per inviare e ricevere dati con le schede di rete:
```c
i32 vrecv_nic(struct pci_device* nic, void* data, u32 len)
{
    // virtual recv (binding al recv del driver specifico)
    return ((net_ops_t*) nic->priv_methods)->recv(nic, data, len);
}


i32 vsend_nic(struct pci_device* nic, void* data, u32 len) 
{
    // virtual send (binding al send del driver specifico)
    return ((net_ops_t*) nic->priv_methods)->send(nic, data, len);
}
```

### Riassunto

Ricapitolando, lo schema che otteniamo alla fine è:
```txt

                          Lettura PCI con
                       search_all_device_pci()
                    porta alle seguenti strutture

     pci_dev_list_t*     pci_dev_list_t*      pci_dev_list_t*
          nics               gpus                  ...
            \                  |                   /
             \                 |                  /
              +-------- struct pci_device -------+
                        /                \
                       /                  \
                 void* priv              void* priv_methods
                      |                  /        |        \
                      v           net_ops_t     gpu_ops_t     ..._ops_t
                    struct            |            |              |
             *<driver>_dev_t     foo driver     foo driver     foo driver
                                     nic           gpu            ...


                  livelli tcp/ip superiori
                       |          |
                    vsend()   vrecv()      |
                       \       /           |-> livello 1
                 struct pci_device* nic    |
```

## 2. Livello Ethernet

Il livello 1 sa solo spostare byte da e verso la scheda (`vsend_nic` / `vrecv_nic`).
Il livello ethernet da' un significato a quei byte: li organizza in **frame**, cioe' pacchetti
con un mittente, un destinatario e il tipo di contenuto.

Ogni frame ha un header di 14 byte:

| mac dst | mac src | ethertype | payload       |
|---------|---------|-----------|---------------|
| 6 B     | 6 B     | 2 B       | 46 - 1500 B   |

- `mac dst`: scheda a cui e' destinato il frame (`FF:FF:FF:FF:FF:FF` = broadcast, a tutte le schede della LAN)
- `ethertype`: dice a chi passare il payload (`0x0806` ARP, `0x0800` IPv4)
- il payload minimo e' 46 byte: i frame piu' corti vengono riempiti con padding fino a 60 byte

### Architettura

```
             \        /             |
           ethernet_send()          +----- layer 2
                 |
            vsend_nic()             |
            /    |    \             |
   driver_1.c    |     driver_3.c   +----- layer 1
                 |                  |
             driver_2.c             |


    arp_handle()  ipv4_dispatcher()  |
            \        /               |
        ethernet_dispatcher()        +----- layer 2
                |                    |
          ethernet_recv()            |
                |
            vrecv_nic()             |
            /    |    \             |
   driver_1.c    |     driver_3.c   +----- layer 1
                 |                  |
             driver_2.c             |
```

### netif e configurazione (net.con)

Per comunicare in rete una scheda ha bisogno anche di ip, maschera e gateway.

Queste non sono proprietà dell'hardware ma configurazione: le decide il kernel (qui leggendo il file `net.con`) e possono cambiare mentre il sistema è acceso.

Metterle in `pci_device` sarebbe un errore logico, perché anche una GPU si ritroverebbe con un campo ip.

Per questo si aggiunge la `struct netif` (network interface), che unisce una scheda (`nic`) alla sua configurazione ip:

```c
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
```

Il massimo numero di nic consentite per ogni singola macchina viene impostato con la macro MAX_NETIF e il numero effettivo di interfacce occupate e' rappresentato da `act_num_netif`.

I dispositivi identificati vengono aggiunti all'array usando la funzione `netif_add`, che assegna il valore 0 di default a ip, mask e gateway di ogni singola scheda di rete (sono informazioni che vengono aggiunte in un secondo momento):

```c
void netif_add(struct pci_device* nic)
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


void init_nic_driver(struct pci_device* nic)
{
    net_ops_t* methods_nic;
    if (IS_RTL8139_CHIP(nic)) {
        init_rtl8139(nic);
        goto out;
    }
    // ...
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
```


`init_scheda_rete()`, dopo aver inizializzato tutte le schede di rete deve verificare se le schede hanno già assegnato un ip, maschera e gateway.

Per fare questo, si usa il driver FAT16 per la lettura dei file su disco.
è stato creato un file chiamato `net.con` che contiene le informazioni mac - ip/mask - gw:

```conf
# mac                ip/prefisso     gateway
52:54:00:12:34:56    10.0.2.15/24    10.0.2.2
52:54:00:12:34:57    10.0.3.15/24    10.0.3.2
```

Viene inserito esternamente tramite Makefile (per il momento, quando finirò la write del driver FAT16 aggiungerò un comando per settare e memorizzare le informazioni dall'os) sul disco e letto dal kernel all'avvio:


```c
/*
* ==== configurazione ip delle schede (net.con) ====
* il file sta sul disco fat accanto a config.con (lo copia il Makefile).
* una riga per scheda, riconosciuta dal mac:
*
*   # mac              ip/prefisso    gateway
*   52:54:00:12:34:56  10.0.2.15/24   10.0.2.2
*
* il gateway puo' mancare o valere "-". righe vuote e commenti (#) vengono saltati
*/
#define NET_CONF_PATH "0:/net.con"


void init_scheda_rete()
{
    /*
    * nb: Per chiamare questa funzione bisogna prima aver chiamato
    * disk_search_and_init() a causa di netif_load_config()
    * (esegue lettura dal disco)
    */

    if (!nics)
        return;

    for (size_t idx = 0; idx != nics->tot_num_device; idx++)
        init_nic_driver(&nics->dev[idx]);

    netif_load_config(NET_CONF_PATH);
}
```

### Come funzionano i pacchetti a livello ethernet

Ethernet funziona solo dentro la rete locale e conosce solo indirizzi mac.
Per questo serve ARP, che traduce un ip nel mac corrispondente.

Per gestire i pacchetti ethernet si crea una struct `ethernet_frame`:
```c

struct ethernet_frame {
    u8 dst[6];
    u8 src[6];
    u16 ethertype;
    u8 payload[];
} __attribute__((packed));

```

Che sarebbe l'equivalente dello schema visto sopra:

| mac dst           | mac src           | ethertype |         payload          |
|-------------------|-------------------|-----------|--------------------------|
| 6 B               | 6 B               | 2 B       |   46 - 1500 B            |
| FF:FF:FF:FF:FF:FF | 52:54:00:12:34:56 | 0x0806    | struct livello superiore |

---

`ethernet_send()` viene chiamata dai livelli superiori dell'architettura tcp/ip.

```c
i32 ethernet_send(netif_t* iface, u8* dst, u16 ethertype, void* payload, u32 payload_len)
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
```

Ad esempio ARP la usa cosi': la `struct arp_packet` diventa il payload del frame ethernet e `sizeof(struct arp_packet)` (28 byte) la sua lunghezza.

NB: sia l'ethertype sia i campi del pacchetto arp vanno scritti in big endian (network byte order), per questo si usano `htons_16b()` e `htons_32b()`:

```c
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


i32 arp_send_packet(netif_t* iface, u16 ethertype, u16 oper,
                    u8* dst, u8* tha, u32 tpa)
{
    struct pci_device* nic = iface->nic;
    struct arp_packet arp = {0};

    arp.htype = htons_16b(1);
    arp.ptype = htons_16b(0x0800);
    arp.hlen  = 6;
    arp.plen  = 4;
    arp.oper  = htons_16b(oper);

    memcpy(arp.sha, ((net_ops_t*) nic->priv_methods)->get_mac_addr_dev(nic), 6);

    arp.spa = htons_32b(iface->ip);

    memcpy(arp.tha, tha, 6);
    arp.tpa = htons_32b(tpa);

    return ethernet_send(iface, dst, ethertype, &arp, sizeof(arp));
}
```

### Ricezione dei frame

`ethernet_recv()` viene chiamata a ogni giro dal main loop del kernel (e da chi sta aspettando una risposta, come `arp_recv()` e il comando `PING`).

Legge tutti i frame arrivati su ogni interfaccia e li passa a `ethernet_dispatcher()`:

```c
void ethernet_recv()
{
    u8 frame[1600];

    for (u32 i = 0; i < act_num_netif; i++) {
        i32 len;
        while ((len = vrecv_nic(netifs[i].nic, frame, sizeof(frame))) > 0)
            ethernet_dispatcher(&netifs[i], frame, len);
    }
}
```

`ethernet_dispatcher()` guarda l'ethertype e consegna il payload al protocollo corretto, togliendo i 14 byte dell'header:

```c
void ethernet_dispatcher(netif_t* iface, u8* frame, u32 len)
{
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
            break; // protocollo non gestito
    }
}
```

NB: `len - 14` puo' comprendere anche il padding (il frame minimo e' di 60 byte).

Per questo i livelli superiori non si fidano di questa lunghezza ma usano la propria (es. `total_length` dell'header IPv4).

### Protocollo ARP

Il livello internet conosce solo indirizzi ip, il livello ethernet solo indirizzi mac.

Per mandare un pacchetto a `10.0.2.2` bisogna prima sapere a che mac corrisponde: ARP (Address Resolution Protocol) fa questa traduzione.

Funziona con due messaggi:

| oper | nome    | dst ethernet                    | significato                              |
|------|---------|---------------------------------|------------------------------------------|
| 1    | request | FF:FF:FF:FF:FF:FF (broadcast)   | "chi ha 10.0.2.2? rispondi a 10.0.2.15"  |
| 2    | reply   | mac di chi ha chiesto (unicast) | "10.0.2.2 e' a 52:55:0a:00:02:02"        |

Nella `struct arp_packet` vista sopra:

- `htype`, `ptype`, `hlen`, `plen`: ARP e' generico, questi campi dicono che si traducono indirizzi IPv4 (4 byte) in indirizzi ethernet (6 byte). Per noi sono sempre `1`, `0x0800`, `6`, `4`
- `sha` / `spa`: mac e ip di chi manda
- `tha` / `tpa`: mac e ip del destinatario. Nella request `tha` vale 0, perche' e' proprio cio' che si sta cercando

Tutte le funzioni di invio usano `arp_send_packet()`, cambiando solo oper, destinatario e target:

```c
i32 arp_send(netif_t* iface, u32 target_ip)
{
    // request in broadcast: "chi ha target_ip?" (tha ancora sconosciuto)
    return arp_send_packet(
        iface, ARP_PROTOCOL, ARP_REQUEST,
        (u8[]){0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, (u8[6]){0}, target_ip
    );
}


i32 arp_send_reply(netif_t* iface, u8* tha, u32 tpa)
{
    // reply solo a chi ha chiesto (unicast): "il nostro ip e' a questo mac"
    return arp_send_packet(iface, ARP_PROTOCOL, ARP_REPLY, tha, tha, tpa);
}
```

#### Cache ARP

Fare una request prima di ogni pacchetto sarebbe lentissimo, quindi le risposte vengono salvate in `arp_table_cache`, un `dict` (`utilities/dict`) con chiave l'ip e valore il mac seguito dal tick in cui e' stato visto:

```txt
  chiave (4 B)        valore (10 B)
+------------+     +------------+------------------+
|  ip (u32)  | --> | mac (6 B)  | last_seen (4 B)  |
+------------+     +------------+------------------+
```

```c
dict_t* arp_table_cache;

void init_arp_table_cache()
{
    // ip to MAC
    arp_table_cache = dict_create(&DICT_KEY_IP, sizeof(u8[6]) + sizeof(u32));
}


void arp_cache_set(u32 ip, u8* mac)
{
    // valore nel dict: mac (6 byte) + timestamp
    u8 val[6 + 4];
    u32 now = pit_ticks;

    memcpy(val, mac, 6);
    memcpy(val + 6, &now, 4);
    dict_set(arp_table_cache, &ip, val);
}


i32 arp_cache_get(u32 ip, u8* mac_out)
{
    // 1 se l'ip e' in cache (mac copiato in mac_out), 0 altrimenti
    u8* val = dict_get(arp_table_cache, &ip);
    if (!val)
        return 0;

    memcpy(mac_out, val, 6);
    return 1;
}
```

Le voci non sono eterne: un host puo' cambiare scheda di rete o ip.

Ogni 60 secondi il PIT alza `entry_dict_arp_flag` e il main loop (`check_arp_cache_status()` in `kernel.c`) cancella le voci piu' vecchie di `ARP_TICKS_LIMIT_ENTRY` (60 secondi), quindi una voce resta in cache tra 60 e 120 secondi.

L'interrupt alza solo il flag e non tocca il dict: se cancellasse lui le voci, potrebbe farlo mentre il kernel sta usando la cache a meta' di una `dict_set()`.

Il contenuto della cache si vede con il comando della shell `ARPTABLE` (`karp_view_table()`).

#### Risolvere un ip: arp_resolve()

`ipv4_send()` chiama `arp_resolve()` sul next hop (il destinatario se e' nella LAN, altrimenti il gateway):

```txt
  ipv4_send()
      |
  arp_resolve() -- ip in cache? --> si': mac trovato
      |
      | no (al massimo 3 volte)
      v
  arp_send()        request in broadcast
      |
  arp_recv()        per al massimo 1 secondo:
      |               ethernet_recv() -> ethernet_dispatcher() -> arp_handle() -> arp_cache_set()
      |               arp_cache_get() -> trovato? mac trovato
      v
     -1             host non raggiungibile
```

```c
// come linux: 1 secondo di attesa per ogni request, al massimo 3 request
#define ARP_TIMEOUT_TICKS (1 * HZ)
#define NUM_ARP_TRY 3


i32 arp_recv(netif_t* iface, u8* mac_out, u32 target_ip)
{
    u32 start = pit_ticks;

    while (pit_ticks - start < ARP_TIMEOUT_TICKS) {
        ethernet_recv();
        if (arp_cache_get(target_ip, mac_out))
            return 1;
    }
    return -1;
}


i32 arp_resolve(netif_t* iface, u32 target_ip, u8* mac_out)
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
```

`arp_recv()` non legge direttamente la reply: chiama `ethernet_recv()`, la reply passa da `arp_handle()` che la salva in cache, e `arp_recv()` guarda solo la cache.

In questo modo anche gli altri frame che arrivano durante l'attesa (es. una request arp di un'altra macchina, un ping) vengono gestiti invece di andare persi.

`pit_ticks - start` e' una sottrazione unsigned: il risultato e' giusto anche quando `pit_ticks` torna a 0.

#### Pacchetti ricevuti: arp_handle()

`arp_handle()` viene chiamata da `ethernet_dispatcher()` per ogni pacchetto arp ricevuto:

```c
void arp_handle(netif_t* iface, u8* data, u32 len)
{
    if (len < sizeof(struct arp_packet))
        return;

    struct arp_packet* arp = (struct arp_packet*) data;

    // non e' il nostro ip (o non ne abbiamo uno): si tengono solo le reply
    if (htons_32b(arp->tpa) != iface->ip || iface->ip == 0) {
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
```

Regole applicate:

- **`tpa` non e' il nostro ip**: il pacchetto non e' per noi, quindi non si risponde. Le request degli altri non vengono salvate, altrimenti chiunque nella LAN potrebbe riempire la nostra cache (cache poisoning)
- **`iface->ip == 0`**: l'interfaccia non e' ancora configurata, non rispondiamo per un ip che non abbiamo
- **`spa == 0`**: e' una probe (RFC 5227), cioe' un host che controlla se un ip e' libero prima di usarlo. Non ha ancora un ip, quindi non va salvato in cache
- **request per il nostro ip**: si salva il mittente (probabilmente ci parlera' subito dopo) e si risponde in unicast

### Protocollo RARP

RARP (Reverse ARP, RFC 903) fa il contrario di ARP: dato un mac, chiede in rete il suo ip.

Era usato dalle macchine senza disco all'avvio per sapere il proprio ip, oggi e' sostituito da DHCP.

Usa lo stesso pacchetto di ARP, cambiano solo:

| campo      | ARP                 | RARP                         |
|------------|---------------------|------------------------------|
| ethertype  | `0x0806`            | `0x8035`                     |
| oper       | 1 request, 2 reply  | 3 request, 4 reply           |
| `tha`      | 0 (cercato)         | mac di cui si vuole l'ip     |
| `tpa`      | ip cercato          | nella reply: l'ip trovato    |

```c
#define RARP_PROTOCOL 0x8035
#define RARP_REQUEST  3
#define RARP_REPLY    4


i32 rarp_send(netif_t* iface, u8* target_mac)
{
    // tha = il mac di cui si vuole l'ip
    return arp_send_packet(
        iface, RARP_PROTOCOL, RARP_REQUEST,
        (u8[]){0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, target_mac, 0
    );
}


i32 rarp_recv(netif_t* iface, u32* ip_out, u8* target_mac)
{
    u8 buffer[1600];
    u32 start = pit_ticks;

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
```

A differenza di `arp_recv()`, `rarp_recv()` legge i frame da sola con `arp_recv_packet()`, perche' `ethernet_dispatcher()` non gestisce l'ethertype `0x8035`: i frame di altri protocolli letti durante l'attesa vengono scartati.

Per il momento il kernel non lo usa (l'ip arriva da `net.con`), e per funzionare serve un server RARP nella LAN (slirp di QEMU non lo ha).

## 3. Livello Internet

Il livello ethernet sa consegnare un frame solo dentro la rete locale, usando i mac.

Il livello internet aggiunge gli indirizzi ip: un pacchetto puo' raggiungere qualsiasi host, anche fuori dalla LAN, passando da un router (il gateway).

Per ogni pacchetto da inviare il livello 3 deve decidere:

- da quale interfaccia farlo uscire
- a chi consegnarlo in LAN (il next hop): il destinatario stesso se e' nella nostra rete, altrimenti il gateway
- come costruire l'header IPv4 che va davanti al payload

```txt
| Ethernet 14 B | IPv4 header 20 B | payload: ICMP / UDP / TCP |
                |        total_length (max 1500)               |
```

### Schema del livello 3

```txt

        icmp_send()         (tcp/udp: da fare)  |
               \              /                 |
                 ipv4_send()                    +----- layer 3
                /          \                    |
       route_lookup()    arp_resolve()          |
                  \        /
                ethernet_send()                 +----- layer 2
                      |
                 vsend_nic()                    +----- layer 1



      icmp_recv()          (tcp/udp: da fare)   |
               \              /                 |
              ipv4_dispatcher()                 +----- layer 3
                      |
             ethernet_dispatcher()              +----- layer 2
                      |
                ethernet_recv()                 |
                      |
                 vrecv_nic()                    +----- layer 1

```

### Header IPv4

Ogni pacchetto ip inizia con un header di (almeno) 20 byte:

| ver_ihl | tos | total_length | identification | flags_fragoff | ttl | protocol | header_checksum | src | dst |
|---------|-----|--------------|----------------|---------------|-----|----------|-----------------|-----|-----|
| 1 B     | 1 B | 2 B          | 2 B            | 2 B           | 1 B | 1 B      | 2 B             | 4 B | 4 B |

```c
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
```

- `ver_ihl`: 4 bit alti la versione (4), 4 bit bassi la lunghezza dell'header in parole da 4 byte. `0x45` = IPv4 con header di 5 * 4 = 20 byte
- `total_length`: lunghezza di header + payload. Non coincide per forza con la lunghezza del frame, per via del padding ethernet
- `identification` / `flags_fragoff`: servono alla frammentazione (un pacchetto troppo grande spezzato in piu' pezzi)
- `ttl`: ogni router lo diminuisce di 1, a 0 il pacchetto viene scartato. Evita che un pacchetto giri all'infinito
- `protocol`: cosa c'e' nel payload, come l'ethertype per ethernet:

```c
#define PROTOCOL_ICMP 0x01
#define PROTOCOL_TCP 0x06
#define PROTOCOL_UDP 0x11
```

La spiegazione completa di ogni campo (TOS, flag, opzioni di source routing) si trova nel commento in `internet.h`.

NB: come per ethernet, tutti i campi da 2 e 4 byte sono in big endian: `htons_16b()` e `htons_32b()` sia in invio sia in ricezione.

### Checksum

L'header ip contiene un checksum per accorgersi se e' stato rovinato durante il viaggio.

E' la somma in complemento a uno di tutte le parole da 16 bit, negata alla fine:

```c
u16 ip_checksum16(const void* data, u32 len)
{
    const u16* p = (const u16*) data;
    u32 sum = 0;

    while (len > 1) {
        sum += *p++;
        len -= 2;
    }

    // byte dispari: si somma come se fosse seguito da uno 0
    if (len) {
        u16 last = 0;
        *(u8*)&last = *(const u8*) p;
        sum += last;
    }

    // fold: i riporti oltre i 16 bit si risommano in basso
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);

    return (u16) ~sum;
}
```

Come si usa:

- **in invio**: si mette il campo checksum a 0, si calcola il checksum sull'header e lo si scrive nel campo
- **in ricezione**: si calcola il checksum sull'header *compreso il campo checksum*. Se il pacchetto e' integro il risultato e' 0

La somma in complemento a uno non dipende dall'ordine dei byte: per questo si possono sommare le parole cosi' come sono in memoria (senza `htons`) e scrivere il risultato senza convertirlo.

La stessa funzione la usa anche ICMP, che ha un suo checksum (il checksum ip copre solo l'header ip, non il payload).

### Tabella di routing

Una macchina puo' avere piu' schede di rete, ognuna in una rete diversa.

Per scegliere da dove far uscire un pacchetto si usa una tabella di routing: ogni riga dice "per arrivare alla rete `net/mask` usa l'interfaccia `iface`, passando dal `gateway` (0 = consegna diretta)".

```c
typedef struct route {
    u32 net;    // rete di destinazione
    u32 mask;
    u32 gateway;
    netif_t* iface;
} route_t;


// al massimo 2 righe per interfaccia
#define MAX_ROUTES (2 * MAX_NETIF)

route_t routes[MAX_ROUTES];
u32 num_routes = 0;
```

La tabella non si scrive a mano: la riempiono `ipv4_set_addr()` e `ipv4_set_gateway()`, chiamate da `netif_load_config()` per ogni riga di `net.con`.

Ogni interfaccia ha al massimo due righe:

- la rete locale (`ip & mask`), senza gateway: gli host qui si raggiungono direttamente
- la route di default `0.0.0.0/0` verso il gateway: ci passa tutto il resto

Esempio pratico, con il `net.con` visto nel livello 2:

| net        | mask            | gateway  | iface   |
|------------|-----------------|----------|---------|
| 10.0.2.0   | 255.255.255.0   | 0        | rtl8139 |
| 0.0.0.0    | 0.0.0.0         | 10.0.2.2 | rtl8139 |
| 10.0.3.0   | 255.255.255.0   | 0        | e1000   |
| 0.0.0.0    | 0.0.0.0         | 10.0.3.2 | e1000   |

```c
i32 ipv4_set_addr(netif_t* iface, u32 ip, u32 mask)
{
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


i32 ipv4_set_gateway(netif_t* iface, u32 gateway)
{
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
```

`route_del()` toglie la vecchia riga dell'interfaccia prima di aggiungere la nuova: cambiare ip o gateway non lascia righe vecchie nella tabella.

---

Per cercare una destinazione si usa `route_lookup()`:

```c
netif_t* route_lookup(u32 dst, u32* next_hop)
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
```

Se piu' righe vanno bene vince quella con la maschera piu' lunga (longest prefix match), cioe' la piu' specifica. La route di default ha maschera 0, quindi viene scelta solo se nessun'altra corrisponde.

Esempi con la tabella sopra:

| dst        | riga scelta      | iface   | next hop  |
|------------|------------------|---------|-----------|
| 10.0.2.16  | 10.0.2.0/24      | rtl8139 | 10.0.2.16 |
| 10.0.3.2   | 10.0.3.0/24      | e1000   | 10.0.3.2  |
| 1.1.1.1    | 0.0.0.0/0 (prima)| rtl8139 | 10.0.2.2  |

Con due route di default (una per scheda) hanno la stessa maschera: vince la prima inserita, quindi quella dell'rtl8139.

Il next hop e' l'ip di cui `arp_resolve()` cerca il mac: per un host fuori dalla LAN il frame ethernet va al mac del gateway, mentre l'header ip mantiene come `dst` l'host finale.

### Invio: ipv4_send()

```c
i32 ipv4_send(u32 dst, u8 protocol, void* payload, u16 payload_len)
{
    if (payload_len > 1480)
        return -1;

    // interfaccia e prossimo salto (dst o gateway) li sceglie la tabella di routing
    u32 next_hop;
    netif_t* iface = route_lookup(dst, &next_hop);
    if (!iface)
        return -1;

    u8 mac[6];
    if (arp_resolve(iface, next_hop, mac) != 1)
        return -1;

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

    i32 res = ethernet_send(
        iface, (u8*) mac, PROTOCOL_IPV4, container_ip, 20 + payload_len
    );

    kfree(container_ip);
    return res;
}
```

I passi sono:

1. `payload_len` al massimo 1480: 1500 (payload massimo ethernet) - 20 di header ip. I pacchetti piu' grandi andrebbero frammentati, cosa che non facciamo
2. `route_lookup()` sceglie interfaccia e next hop
3. `arp_resolve()` trova il mac del next hop (cache o request in rete)
4. si costruisce l'header (ttl 64 come linux, `identification` diverso per ogni pacchetto) e si calcola il checksum
5. header + payload diventano il payload di `ethernet_send()` con ethertype `0x0800`

### Ricezione: ipv4_dispatcher()

`ethernet_dispatcher()` passa a `ipv4_dispatcher()` tutti i frame con ethertype `0x0800`.

Prima di guardare il payload bisogna controllare che l'header sia valido, poi si consegna il payload al protocollo indicato da `protocol`.

I controlli stanno fuori dallo switch: valgono per ICMP, TCP e UDP allo stesso modo, cosi' non vanno duplicati in ogni protocollo.

```c
void ipv4_dispatcher(netif_t* iface, u8* data, u32 len)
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
```

Controlli fatti:

- **versione**: deve essere 4, i pacchetti IPv6 hanno un header diverso
- **ihl**: l'header puo' essere piu' lungo di 20 byte (opzioni), quindi il payload inizia a `data + ihl` e non sempre a `data + 20`
- **total_length**: se e' piu' grande del frame il pacchetto e' arrivato tagliato. Se e' piu' piccolo la differenza e' padding ethernet: per questo la lunghezza del payload e' `tot - ihl` e non `len - ihl`
- **checksum**: calcolato sull'header ricevuto deve dare 0
- **dst**: il pacchetto deve essere per il nostro ip (non facciamo da router, quindi non inoltriamo i pacchetti degli altri)

Al protocollo superiore arrivano gia' `src` in ordine host, il puntatore al payload e la sua lunghezza reale.

### Protocollo ICMP

ICMP (Internet Control Message Protocol, RFC 792) serve a mandare messaggi di controllo tra host: errori (host irraggiungibile, ttl scaduto, ...) e test di raggiungibilita'.

Viaggia dentro un pacchetto ip con `protocol = 1`:

```txt
| Ethernet 14 B | IPv4 header 20 B | ICMP header 8 B | dati |
                                   |   checksum su tutto questo  |
```

```c
typedef struct icmp_header {
    u8 type;
    u8 code;
    u16 checksum;
    u16 id;
    u16 sequence;
} __attribute__((packed)) icmp_header_t;
```

- `type` / `code`: che messaggio e'. Per ora gestiamo solo i due usati dal ping:

| type | code | nome          | significato                          |
|------|------|---------------|--------------------------------------|
| 8    | 0    | echo request  | "ci sei?"                            |
| 0    | 0    | echo reply    | "si', ci sono" (stessi id, seq, dati) |

- `checksum`: a differenza di quello ip copre tutto il messaggio icmp, header + dati
- `id`: identifica chi ha mandato la request (es. il processo ping)
- `sequence`: numero della request, per capire a quale request risponde una reply

```c
#define ICMP_ECHO_REPLY     0
#define ICMP_ECHO_REQUEST   8
```

---

`icmp_send()` costruisce il messaggio e lo passa a `ipv4_send()`:

```c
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
```

`icmp_recv()` viene chiamata da `ipv4_dispatcher()` con il messaggio icmp gia' separato dall'header ip:

```c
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
```

- **echo request**: chiunque ci faccia un ping riceve una reply con gli stessi `id`, `seq` e dati. Cosi' anche un'altra macchina (o un'altra enigmaOS) puo' verificare che siamo raggiungibili
- **echo reply**: e' la risposta a un nostro ping, viene passata al comando della shell con `ping_reply()`

### Comando PING

Il comando `PING a.b.c.d` della shell usa ICMP per verificare se un host e' raggiungibile e quanto ci mette a rispondere:

```txt
>>> PING 10.0.2.2

PING 10.0.2.2
reply da 10.0.2.2: seq 1 tempo 0 ms
reply da 10.0.2.2: seq 2 tempo 0 ms
reply da 10.0.2.2: seq 3 tempo 0 ms
reply da 10.0.2.2: seq 4 tempo 0 ms
4 inviati, 4 ricevuti
>>>
```

Per ogni sequenza (4 in tutto, una al secondo come il ping di linux):

1. `icmp_send()` manda una echo request con id `PING_ID` e la sequenza corrente. Se manca la route o l'arp non risponde stampa "invio fallito"
2. si chiama `ethernet_recv()` finche' non arriva la reply o passa 1 secondo (timeout)
3. la reply attraversa tutti i livelli fino a `icmp_recv()`, che chiama `ping_reply()`:

```c
#define NUM_PING 4
#define PING_TIMEOUT_TICKS (1 * HZ)
#define PING_ID 0xE1A0

static volatile u16 ping_last_seq = 0;


void ping_reply(u32 src, u16 id, u16 seq)
{
    // da chiamare per ogni echo reply (type 0) ricevuta, id e seq in ordine host
    (void) src;
    if (id == PING_ID)
        ping_last_seq = seq;
}
```

`ping_reply()` si limita a salvare la sequenza ricevuta: il comando la confronta con quella attesa. Le reply con un altro `id` non sono nostre e vengono ignorate.

Il tempo e' misurato con `pit_ticks`, quindi ha la risoluzione del PIT: con `HZ = 20` un tick vale 50 ms. Le reply piu' veloci (come quelle di slirp) risultano 0 ms.

Ricapitolando, il percorso completo di un ping e':

```txt

    enigmaOS                                        host 10.0.2.2

    PING 10.0.2.2
        |
    icmp_send()           echo request
        |
    ipv4_send()  -- route_lookup(), arp_resolve()
        |
    ethernet_send()
        |
    vsend_nic()   ---------------------------->     icmp echo request
                                                           |
    vrecv_nic()   <----------------------------     icmp echo reply
        |
    ethernet_recv() -> ethernet_dispatcher()
        |
    ipv4_dispatcher()
        |
    icmp_recv()
        |
    ping_reply()  -> "reply da 10.0.2.2: seq 1 ..."

```

### Limiti attuali

- **frammentazione**: i pacchetti piu' grandi di 1480 byte non vengono spezzati in invio e i frammenti ricevuti non vengono riassemblati
- **routing**: non facciamo da router, i pacchetti con `dst` diverso dal nostro ip vengono scartati
- **ICMP**: gestiti solo echo request e reply. Gli errori (destination unreachable, time exceeded) non vengono ne' generati ne' letti
- **opzioni ip**: l'header con opzioni viene accettato (si salta a `data + ihl`) ma le opzioni non vengono lette
- **TCP / UDP**: lo switch di `ipv4_dispatcher()` ha gia' i casi, i protocolli sono ancora da scrivere

## **link utili**

- https://it.wikipedia.org/wiki/Peripheral_Component_Interconnect
- https://wiki.osdev.org/PCI#The_PCI_Bus
- https://wiki.osdev.org/RTL8139
- https://docs.kernel.org/translations/it_IT/process/coding-style.html

### Author

- naga272
