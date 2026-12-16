#ifndef RTL8139_H
#define RTL8139_H

#include "utilities/pci/pci.h"

#define MAR0  0x08
#define MAR1  0x09
#define MAR2  0x0A
#define MAR3  0x0B
#define MAR4  0x0C
#define MAR5  0x0D
#define MAR6  0x0E
#define MAR7  0x0F

#define TSD0  0x10
#define TSD1  0x14
#define TSD2  0x18
#define TSD3  0x1C

#define TSAD0 0x20
#define TSAD1 0x24
#define TSAD2 0x28
#define TSAD3 0x2C

// 4 descrittori TX usati a turno: registri TSD0 + 4 * i e TSAD0 + 4 * i
#define NUM_TX_DESC 4

// bit 13 di TSD: 1 = slot libero (la nic ha finito di leggere il buffer)
#define TSD_OWN (1 << 13)

// indirizzo del ring RX
#define RBSTART     0x30
// reset, accensione di RX/TX, ring vuoto
#define CR          0x37
// fin dove il driver ha letto il ring
#define CAPR        0x38
// dove la scheda scrivera' il prossimo byte
#define CBR         0x3A
// quali eventi generano un IRQ
#define IMR         0x3C
// eventi successi
#define ISR         0x3E
// configurazione TX
#define TCR         0x40
// configurazione RX
#define RCR         0x44
// debug: pacchetti persi per FIFO RX piena
#define MPC         0x4C
// sblocca la scrittura dei registri CONFIG
#define reg9346CR   0x50
// LED, Wake-on-LAN, power management
#define CONFIG1     0x52


#define RX_RING 8192
#define ALIGNMENT 16 
// con WRAP = 1 il frame che sfora il ring continua qui: 2048 come linux
#define RX_WRAP_PAD 2048
#define RX_BUFFER (RX_RING + ALIGNMENT + RX_WRAP_PAD)
#define TX_BUFFER 2048

#define TCR_LOOPBACK ((1 << 17) | (1 << 18))


// header che la scheda scrive davanti a ogni frame nel ring rx
typedef struct rtl8139_rx_hdr {
    u16 status;
    u16 length;     // include i 4 byte di crc
} __attribute__((packed)) rtl8139_rx_hdr_t;


// i descrittori tx sono registri (TSAD/TSD): in ram restano solo i buffer
typedef struct rtl8139_ring {
    u32 cur_tx;             // prossimo slot tx (0..3)
    u32 cur_rx;             // offset in byte nel ring rx, non un indice
    u8 tx_buffer[NUM_TX_DESC][TX_BUFFER] __attribute__((aligned(16)));
    u8 rx_buffer[RX_BUFFER] __attribute__((aligned(16)));
} rtl8139_ring_t;


/*
* struct incapsulata da pci_device
* pci_device->priv = (void*) struct rtl8139_device
*/
typedef struct rtl8139_device {
    u32 io_base;            // bar0: porte i/o
    u8 mac[6];
    rtl8139_ring_t ring;
} rtl8139_dev_t;


/*
typedef struct rtl8139_device {
    u32 io_base;
    u8 mac[6];
    u32 cur_tx;
    u32 cur_rx;
    u8 tx_buffer[NUM_TX_DESC][TX_BUFFER] __attribute__((aligned(16)));
    u8 rx_buffer[RX_BUFFER] __attribute__((aligned(16)));
} rtl8139_dev_t;
*/

void init_rtl8139(struct pci_device*);
extern void init_rtl8139(struct pci_device*);

#endif
