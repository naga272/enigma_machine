#include "utilities/net/net.h"
#include "utilities/net/drivers/e1000.h"
#include "utilities/memory/heap/malloc.h"
#include "utilities/video/kprintf.h"
#include "utilities/string/string.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("driver per la gestione e configurazione dei dispositivi intel e1000 (82540em)");


/*
* fonte: intel "pci/pci-x family of gigabit ethernet controllers
* software developer's manual" (8254x), rev. 4.0, marzo 2009.
* registri, bit e scelte sono spiegati in docs/docs_e1000.md
*/


O3 ainline u32 e1000_read(e1000_dev_t* e1000, u32 reg)
{
    // registri a 32 bit in mmio: volatile, cosi' ogni accesso arriva davvero alla scheda
    return *(volatile u32*) (e1000->mmio + reg);
}


O3 ainline void e1000_write(e1000_dev_t* e1000, u32 reg, u32 val)
{
    *(volatile u32*) (e1000->mmio + reg) = val;
}


O3 ainline void e1000_delay(u32 us)
{
    // una scrittura sulla porta 0x80 (codici post) dura circa 1 us
    for (u32 i = 0; i < us; i++)
        outb(0x80, 0);
}


O3 ainline uchar* get_name_dev_e1000(struct pci_device* nic)
{
    return (uchar*) "e1000 (82540EM)";
}


O3 ainline uchar* get_vendor_dev_e1000(struct pci_device* nic)
{
    return (uchar*) "Intel Corporation";
}


O3 ainline void insert_mac_addr_in_struct_e1000(e1000_dev_t* e1000)
{
    /*
    * la scheda copia il mac dalla eeprom in RAL0/RAH0 (manuale 5.6.1):
    * RAL0 = byte 0-3, i 16 bit bassi di RAH0 = byte 4-5
    */
    u32 ral = e1000_read(e1000, E1000_RAL0);
    u32 rah = e1000_read(e1000, E1000_RAH0);

    for (u8 i = 0; i < 4; i++)
        e1000->mac[i] = (u8) (ral >> (8 * i));

    e1000->mac[4] = (u8) rah;
    e1000->mac[5] = (u8) (rah >> 8);
}


O3 ainline u8* get_mac_addr_dev_e1000(struct pci_device* nic)
{
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;
    return e1000->mac;
}


O3 ainline void print_mac_e1000(struct pci_device* nic)
{
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;

    kprintf(
        "mac address: %x:%x:%x:%x:%x:%x\n",
        e1000->mac[0],
        e1000->mac[1],
        e1000->mac[2],
        e1000->mac[3],
        e1000->mac[4],
        e1000->mac[5]
    );
}


O3 ainline void reset_e1000(struct pci_device* nic)
{
    /*
    * reset completo: registri ai valori iniziali, anelli e fifo vuoti.
    * la config pci resta, il mac torna in RAL0/RAH0 dalla eeprom
    */
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;

    // niente interrupt: si lavora in polling come con l'rtl8139
    e1000_write(e1000, E1000_IMC, 0xFFFFFFFF);

    e1000_write(e1000, E1000_CTRL, e1000_read(e1000, E1000_CTRL) | E1000_CTRL_RST);

    // il manuale chiede circa 1 us prima di rileggere CTRL o toccare altri registri
    e1000_delay(10);

    u32 timeout = 1000000;
    while (e1000_read(e1000, E1000_CTRL) & E1000_CTRL_RST) {
        if (--timeout == 0) {
            kprintf("e1000: il reset non finisce\n");
            break;
        }
    }

    // la scheda rilegge la eeprom: 5 ms di margine prima di riscrivere RAL0/RAH0
    e1000_delay(5000);

    // interrupt di nuovo spenti, cause pendenti azzerate (ICR si azzera leggendolo)
    e1000_write(e1000, E1000_IMC, 0xFFFFFFFF);
    e1000_read(e1000, E1000_ICR);
}


O3 ainline void init_rx_buffer_e1000(struct pci_device* nic)
{
    /*
    * anello rx (manuale 14.4): ogni descrittore punta al suo buffer da 2048 byte,
    * la scheda ci scrive il frame via dma e poi mette DD nello status
    */
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;
    e1000_desc_t *desc = (e1000_desc_t*) &e1000->desc;
    u8* mac = e1000->mac;

    // filtro unicast: il nostro mac con AV = 1. prima RAL e poi RAH (manuale 13.5.3)
    e1000_write(
        e1000,
        E1000_RAL0,
        (u32) mac[0] | ((u32) mac[1] << 8) | ((u32) mac[2] << 16) | ((u32) mac[3] << 24)
    );
    e1000_write(e1000, E1000_RAH0, (u32) mac[4] | ((u32) mac[5] << 8) | E1000_RAH_AV);

    // nessun multicast
    for (u32 i = 0; i < 128; i++)
        e1000_write(e1000, E1000_MTA + 4 * i, 0);

    for (u32 i = 0; i < E1000_NUM_RX_DESC; i++) {
        volatile e1000_rx_desc_t *rx_desc = &desc->rx_desc[i];

        rx_desc->addr = (u32) desc->rx_buffer[i];
        rx_desc->status = 0;
    }

    e1000_write(e1000, E1000_RDBAL, (u32) desc->rx_desc);
    e1000_write(e1000, E1000_RDBAH, 0);
    e1000_write(e1000, E1000_RDLEN, sizeof(desc->rx_desc));

    // testa sul primo, coda sull'ultimo: la scheda puo' riempire tutti i descrittori tranne uno
    e1000_write(e1000, E1000_RDH, 0);
    e1000_write(e1000, E1000_RDT, E1000_NUM_RX_DESC - 1);
    desc->cur_rx = 0;

    // broadcast (richieste arp), buffer da 2048 (BSIZE = 00), crc tolto. EN lo accende power_on
    e1000_write(e1000, E1000_RCTL, E1000_RCTL_BAM | E1000_RCTL_SECRC);
}


O3 ainline void init_tx_buffer_e1000(struct pci_device* nic)
{
    /*
    * anello tx (manuale 14.5): ogni descrittore ha il suo buffer fisso.
    * DD = 1 su tutti: all'inizio sono tutti liberi
    */
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;
    e1000_desc_t* desc = &e1000->desc;
 
    for (u32 i = 0; i < E1000_NUM_TX_DESC; i++) {
        volatile e1000_tx_desc_t* tx_desc = &desc->tx_desc[i];
        tx_desc->addr = (u32) desc->tx_buffer[i];
        tx_desc->cmd = 0;
        tx_desc->status = E1000_TXD_DD;
    }

    e1000_write(e1000, E1000_TDBAL, (u32) desc->tx_desc);
    e1000_write(e1000, E1000_TDBAH, 0);
    e1000_write(e1000, E1000_TDLEN, sizeof(desc->tx_desc));

    // testa = coda -> niente da inviare
    e1000_write(e1000, E1000_TDH, 0);
    e1000_write(e1000, E1000_TDT, 0);
    desc->cur_tx = 0;

    // frame corti allungati a 64 byte, collisioni per il full duplex. EN lo accende power_on
    e1000_write(e1000, E1000_TCTL, E1000_TCTL_PSP | E1000_TCTL_CT | E1000_TCTL_COLD);
    e1000_write(e1000, E1000_TIPG, E1000_TIPG_VALUE);
}


O3 ainline void power_on_e1000(struct pci_device* nic)
{
    /*
    * equivalente di CR = 0x0C sull'rtl8139:
    * SLU e ASDE fanno usare al mac il link del phy interno (manuale 14.3),
    * poi si accendono rx e tx
    */
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;

    e1000_write(
        e1000,
        E1000_CTRL,
        e1000_read(e1000, E1000_CTRL) | E1000_CTRL_SLU | E1000_CTRL_ASDE
    );
    e1000_write(e1000, E1000_RCTL, e1000_read(e1000, E1000_RCTL) | E1000_RCTL_EN);
    e1000_write(e1000, E1000_TCTL, e1000_read(e1000, E1000_TCTL) | E1000_TCTL_EN);
}


O3 ainline i32 send_e1000(struct pci_device* nic, void* data, u32 len)
{
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;

    if (!e1000 || !data || len == 0 || len > 1514)
        return -1;

    // la scheda usa i descrittori in ordine: cur_tx e' il prossimo
    u32 i = e1000->desc.cur_tx;
    volatile e1000_tx_desc_t* desc = &e1000->desc.tx_desc[i];

    // DD = 1: la scheda ha finito con il frame che c'era prima in questo descrittore
    u32 timeout = 1000000;
    while (!(desc->status & E1000_TXD_DD)) {
        if (--timeout == 0)
            return -1;
    }

    memcpy(e1000->desc.tx_buffer[i], data, len);

    desc->length = (u16) len;
    desc->cmd = E1000_TXD_EOP | E1000_TXD_IFCS | E1000_TXD_RS;
    desc->status = 0;

    // spostare la coda fa partire l'invio: la scheda manda i descrittori fino a TDT escluso
    e1000->desc.cur_tx = (i + 1) % E1000_NUM_TX_DESC;
    e1000_write(e1000, E1000_TDT, e1000->desc.cur_tx);

    return len;
}


O3 ainline i32 recv_e1000(struct pci_device* nic, void* out, u32 max_len)
{
    /*
    * non bloccante come recv_rtl8139: 0 se non e' arrivato niente, -1 se errore,
    * altrimenti len. i frame con errori si scartano e si passa al successivo
    */
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;

    if (!e1000 || !out)
        return -1;

    for (;;) {
        u32 i = e1000->desc.cur_rx;
        volatile e1000_rx_desc_t* desc = &e1000->desc.rx_desc[i];

        // DD = 0: la scheda non ha ancora riempito questo descrittore
        if (!(desc->status & E1000_RXD_DD))
            return 0;

        u32 len = desc->length;

        // EOP = 0: frame spezzato su piu' buffer, con 2048 byte non succede. lo scarto
        u8 ok = (desc->status & E1000_RXD_EOP) && !desc->errors && len <= max_len;

        if (ok)
            memcpy(out, e1000->desc.rx_buffer[i], len);

        // il descrittore torna alla scheda: diventa la nuova coda
        desc->status = 0;
        e1000->desc.cur_rx = (i + 1) % E1000_NUM_RX_DESC;
        e1000_write(e1000, E1000_RDT, i);

        if (ok)
            return len;
    }
}


O3 ainline i32 get_bar0_dev_e1000(struct pci_device* nic)
{
    e1000_dev_t* e1000 = (e1000_dev_t*) nic->priv;
    return (i32) (u32) e1000->mmio;
}


O3 void init_e1000(struct pci_device* device)
{
    e1000_dev_t* e1000 = (e1000_dev_t*) kcalloc(sizeof(e1000_dev_t));
    if (!e1000)
        set_message_x_panic((uchar*) "alloc error struct e1000_dev_t");

    net_ops_t* ops_e1000 = (net_ops_t*) kcalloc(sizeof(net_ops_t));
    if (!ops_e1000)
        set_message_x_panic((uchar*) "alloc error struct ops_e1000");

    device->priv = (void*) e1000;

    // bar0 e' una finestra mmio da 128 kb
    // con il paging identity mapped l'indirizzo si usa cosi' com'e'
    e1000->mmio = (volatile u8*) (u32) device->bar[0].addr;
    e1000->desc.cur_rx = 0;
    e1000->desc.cur_tx = 0;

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
