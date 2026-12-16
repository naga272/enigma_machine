#include "utilities/net/net.h"
#include "utilities/net/drivers/rtl8139.h"
#include "utilities/memory/heap/malloc.h"
#include "utilities/video/kprintf.h"
#include "utilities/string/string.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("driver per la gestione e configurazione dei dispositivi rtl8139");


extern void print_hex(size_t);


#define RTL_RX_OK   (1 << 0)
#define RTL_RX_ERR  (1 << 1)


O3 ainline uchar* get_name_dev_rtl8139(struct pci_device* nic)
{
    return (uchar*) "rtl8139";
}


O3 ainline uchar* get_vendor_dev_rtl8139(struct pci_device* nic)
{
    return (uchar*) "Realtek Semiconductor";
}


O3 ainline void insert_mac_addr_in_struct(rtl8139_dev_t* rtl)
{
    /*
    * Tramite l'indirizzo di BAR0 ricavato durante lo scan del PCI
    * si prende il mac address, coppia per coppia
    * */
    for (u8 i = 0; i < 6; i++)
        rtl->mac[i] = insb(rtl->io_base + i);
}


O3 ainline u8* get_mac_addr_dev(struct pci_device* nic)
{
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;
    return rtl->mac;
}


O3 ainline void print_mac(struct pci_device* nic)
{
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;

    kprintf(
        "mac address: %x:%x:%x:%x:%x:%x\n",
        rtl->mac[0],
        rtl->mac[1],
        rtl->mac[2],
        rtl->mac[3],
        rtl->mac[4],
        rtl->mac[5]
    );
}


O3 ainline void reset_rtl8139(struct pci_device* nic)
{
    /*
    * A questo punto rtl potrebbe avere i registri ancora sporchi
    * causa operazioni fatte l'ultima volta all'accensione della macchina,
    * quindi mi occupo di pulire tutto il contenuto (evita bug).
    */
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;

    // set the LWAKE + LWPTN to active high. this should essentially *power on* the device.
    outb(rtl->io_base + 0x52, 0x0);

    // software reset
    outb(rtl->io_base + CR, 0x10);

    // il reset non e' istantaneo, aspetta che finisca
    while ((insb(rtl->io_base + CR) & 0x10) != 0);
}


O3 ainline void check_isr(struct pci_device* nic)
{
    /* Interrupt Status Register
    * La RTL8139 aggiorna alcuni bit quando succedono eventi:
    * - pacchetto ricevuto
    * - trasmissione completata
    * - errore TX
    * - errore RX
    * - buffer overflow
    *
    * TX OK: 0x0004
    * RX OK: 0x0001
    * TX Error: 0x0008
    * NIC non sta processando: 0x0000
    */
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;

    if (!rtl)
        return;

    u16 isr = insw(rtl->io_base + 0x3E);

    print((uchar*) "\nISR: ");
    print_hex((u32) isr);

    // clear interrupt flags
    outw(rtl->io_base + 0x3E, isr);
}


O3 ainline i32 send_rtl8139(struct pci_device* dev, void* data, u32 len)
{
    rtl8139_dev_t* rtl = dev->priv;

    if (!rtl || !data || len == 0 || len > 1514)
        return -1;

    // la nic usa i 4 descrittori a turno: cur_tx e' quello che si aspetta
    u32 i = rtl->ring.cur_tx;
    u32 tsd = rtl->io_base + TSD0 + 4 * i;

    // OWN = 1: la nic ha finito di leggere il buffer di questo slot
    u32 timeout = 1000000;
    while (!(insl(tsd) & TSD_OWN)) {
        if (--timeout == 0)
            return -1;
    }

    memcpy(rtl->ring.tx_buffer[i], data, len);

    // scrivere la lunghezza azzera OWN e fa partire l'invio
    outl(tsd, len);

    rtl->ring.cur_tx = (i + 1) % NUM_TX_DESC;

    return len;
}


O3 ainline void dump_regs_rtl8139(struct pci_device* dev)
{
    /* Mi aiuta per il debug: registri della nic e inizio del ring rx */
    rtl8139_dev_t* rtl = dev->priv;

    print((uchar*) "ISR: ");
    print_hex((u32) insw(rtl->io_base + 0x3E));
    print((uchar*) "\n");

    print((uchar*) "CR: ");
    print_hex((u32) insb(rtl->io_base + CR));
    print((uchar*) "\n");

    print((uchar*) "CAPR: ");
    print_hex((u32) insw(rtl->io_base + CAPR));
    print((uchar*) "\n");

    // CBR (Current Buffer Address, 0x3A): posizione dove la nic sta
    // per scrivere il prossimo byte nel ring rx. Se resta 0/invariato
    // anche dopo l'arrivo di un pacchetto (visibile con wireshark),
    // vuol dire che la nic non lo ha mai scritto in memoria (filtro
    // RCR/RE non attivi davvero), non che e' un problema di lettura
    // software dell'ISR.
    print((uchar*) "CBR: ");
    print_hex((u32) insw(rtl->io_base + 0x3A));
    print((uchar*) "\n");
    // RBSTART riletto dal registro (0x30): deve combaciare con
    // l'indirizzo reale di rtl->ring.rx_buffer. Se non combaciano,
    // la nic sta scrivendo (o tentando di scrivere) altrove.
    print((uchar*) "RBSTART reg: ");
    print_hex(insl(rtl->io_base + 0x30));
    print((uchar*) "\n");

    print((uchar*) "rx_buffer ptr: ");
    print_hex((u32) rtl->ring.rx_buffer);
    print((uchar*) "\n");

    // RCR riletto (0x44): conferma che AAP/APM/AM/AB siano
    // davvero persistiti sul device.
    print((uchar*) "RCR reg: ");
    print_hex(insl(rtl->io_base + RCR));
    print((uchar*) "\n");

    // MPC (Missed Packet Counter, 0x4C): se > 0, la nic ha visto
    // pacchetti sul cavo ma non e' riuscita a scriverli in RAM
    // (es. bus mastering disabilitato / dma fallita) -> problema
    // lato pci/dma, non lato filtro RCR.
    print((uchar*) "MPC: ");
    print_hex(insl(rtl->io_base + 0x4C));
    print((uchar*) "\n");

    // PCI Command register (offset 0x04) riletto direttamente dal
    // config space: bit0=I/O space enable, bit2=Bus Master enable.
    // Se bit2 e' a 0, la nic non puo' fisicamente scrivere via DMA
    // in rx_buffer -> spiegherebbe ISR/CBR sempre a 0 a prescindere
    // dal filtro RCR.
    {
        u32 pci_addr =
            (u32) (1 << 31)                 |
            ((u32) dev->bus  << 16)         |
            ((u32) dev->slot << 11)         |
            ((u32) dev->func << 8)          |
            ((u32) (0x04 & 0xFC));

        outl(CONFIG_ADDRESS, pci_addr);
        u32 pci_cmd_status = insl(CONFIG_DATA);

        print((uchar*) "PCI CMD/STATUS: ");
        print_hex(pci_cmd_status);
        print((uchar*) "\n");
    }

    // Dump grezzo dei primi 32 byte del buffer rx, a prescindere
    // da ISR/CBR/MPC: se la nic ha davvero scritto qualcosa via
    // DMA (anche se i registri di stato non lo segnalano), qui
    // vedremo byte diversi da 0 (in particolare i primi 4: status
    // + length dell'header del pacchetto).
    print((uchar*) "rx_buffer[0..31]: ");
    for (u8 i = 0; i < 32; i++) {
        print_hex((u32) rtl->ring.rx_buffer[i]);
        print((uchar*) " ");
    }
    print((uchar*) "\n");
}


O3 ainline i32 recv_rtl8139(struct pci_device* dev, void* out, u32 max_len)
{
    /*
    * non bloccante: 0 se il ring e' vuoto, -1 se errore, altrimenti len.
    * l'attesa la fa chi chiama (es. arp_recv), che controlla il timeout
    */
    rtl8139_dev_t* rtl = dev->priv;

    if (!rtl || !out)
        return -1;

    // 0x01 e' il bit BUFE (Buffer Empty): nessun frame da leggere
    if (insb(rtl->io_base + CR) & 0x01)
        return 0;

    u32 offset = rtl->ring.cur_rx;
    u8* rx_buf = rtl->ring.rx_buffer;

    // offset e' allineato a 4 e < RX_RING: l'header non e' mai spezzato
    volatile rtl8139_rx_hdr_t* hdr = (volatile rtl8139_rx_hdr_t*) (rx_buf + offset);

    u16 status = hdr->status;
    u16 len    = hdr->length;

    if (!(status & RTL_RX_OK))
        return -1;

    // FAE (frame alignment erro)
    if (status & (1 << 1))
        set_message_x_panic((uchar*) "recv status error");

    // length comprende i 4 byte di crc: un frame valido ne ha almeno 4
    if (len < 4 || len > 1518)
        return -1;

    // senza crc, come l'e1000 con SECRC
    u16 frame_len = len - 4;
    u16 copy_len = (frame_len > max_len) ? max_len : frame_len;

    // con WRAP = 1 il frame e' contiguo anche se sfora il ring
    memcpy(out, rx_buf + offset + 4, copy_len);

    // il prossimo header parte dopo header + frame + crc, allineato a 4
    rtl->ring.cur_rx = (offset + len + 4 + 3) & ~3;
    rtl->ring.cur_rx %= RX_RING;

    i32 capr_val = (i32) rtl->ring.cur_rx - 16;
    if (capr_val < 0)
        capr_val += RX_RING;

    outw(rtl->io_base + CAPR, (u16) capr_val);
    outw(rtl->io_base + 0x3E, 0x01);
    return copy_len;
}


O3 ainline void init_rx_buffer_rtl8139(struct pci_device* nic)
{
    /*
     RX Buffer:
    * 8192 + RX ring
    * 16   + alignment
    * 2048 = pad per il frame che sfora il ring (WRAP = 1)
    * ----
    * 10256
    */
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;

    // comunicazione con l'rtl8139 di dove si trova il buffer rx in ram
    outl(rtl->io_base + 0x30, (u32) rtl->ring.rx_buffer);

    // IMR a 0: nessun bit di ISR e' mascherato e' abilitato
    // a generare un IRQ fisico).
    outw(rtl->io_base + 0x3C, 0x0000);

    /*
     0x44 = RCR (Receive Configuration Register)
    * RCR decide:
    * - pacchetti da accettare
    * - dimensione buffer (8, 16, 32, 64 kb)
    * - DMA Burst (quanti dati la NIC trasferisce per burst)
    * - wrapping (quando il buffer finisce, torna allo start)
    *
    * You can enable different "matching" rules:
    *   AB - Accept Broadcast: Accept broadcast packets sent to mac ff:ff:ff:ff:ff:ff
    *   AM - Accept Multicast: Accept multicast packets.
    *   APM - Accept Physical Match: Accept packets send to NIC's MAC address.
    *   AAP - Accept All Packets. Accept all packets (run in promiscuous mode).
    */
    outl(
        rtl->io_base + RCR,
        (1 << 0) |  // AAP - Accept All Packets (promiscuo).
        (1 << 1) |
        (1 << 2) |
        (1 << 3) |
        (1 << 4) |
        (1 << 7)
    );
    // Enable Receive and Transmitter
    outb(rtl->io_base + CR, 0x0C);
}


O3 ainline void init_tx_buffer_rtl8139(struct pci_device* nic)
{
    /*
    * Ogni descrittore ha il suo buffer fisso, quindi i 4 TSAD si scrivono
    * una volta sola. Dopo il reset la nic riparte dallo slot 0: cur_tx pure.
    */
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;

    for (u32 i = 0; i < NUM_TX_DESC; i++)
        outl(rtl->io_base + TSAD0 + 4 * i, (u32) rtl->ring.tx_buffer[i]);

    rtl->ring.cur_tx = 0;
}


O3 ainline void power_on(struct pci_device* nic)
{
    /* 
    * Abilita il CHIP RTL8139 internamente.
    * accensione della scheda di rete tramite CR (command register).
    * 0x04 +  RX Enable
    * 0x08 =  TX Enable
    * ------
    * 0x0C
    */
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;
    outb(rtl->io_base + CR, 0x0C);
}


i32 get_bar0_dev(struct pci_device* nic)
{
    rtl8139_dev_t* rtl = (rtl8139_dev_t*) nic->priv;
    return rtl->io_base;
}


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
    rtl8139->ring.cur_rx = 0;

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
