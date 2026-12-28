#ifndef E1000_H
#define E1000_H

#include "utilities/pci/pci.h"

/*
* intel 82540em (e1000): i registri stanno in mmio a partire da bar0.
* fonte: manuale intel 8254x, rev. 4.0, cap. 13. dettagli in docs/docs_e1000.md
*/

// generali
#define E1000_CTRL      0x0000  // reset, link
#define E1000_STATUS    0x0008  // link, velocita', duplex

// interrupt
#define E1000_ICR       0x00C0  // eventi successi, si azzera leggendolo
#define E1000_IMC       0x00D8  // un bit a 1 spegne quell'interrupt

// ricezione
#define E1000_RCTL      0x0100  // configurazione rx
#define E1000_RDBAL     0x2800  // indirizzo dell'anello rx, 32 bit bassi
#define E1000_RDBAH     0x2804  // indirizzo dell'anello rx, 32 bit alti
#define E1000_RDLEN     0x2808  // dimensione dell'anello rx in byte
#define E1000_RDH       0x2810  // testa: prossimo descrittore che la scheda riempie
#define E1000_RDT       0x2818  // coda: la scheda si ferma prima di questo
#define E1000_MTA       0x5200  // filtro hash dei multicast, 128 registri
#define E1000_RAL0      0x5400  // mac, byte 0-3
#define E1000_RAH0      0x5404  // mac, byte 4-5 e bit AV

// trasmissione
#define E1000_TCTL      0x0400  // configurazione tx
#define E1000_TIPG      0x0410  // pausa fra due frame
#define E1000_TDBAL     0x3800  // indirizzo dell'anello tx, 32 bit bassi
#define E1000_TDBAH     0x3804  // indirizzo dell'anello tx, 32 bit alti
#define E1000_TDLEN     0x3808  // dimensione dell'anello tx in byte
#define E1000_TDH       0x3810  // testa: prossimo descrittore che la scheda invia
#define E1000_TDT       0x3818  // coda: la scheda invia fino a qui, escluso

// bit di CTRL
#define E1000_CTRL_ASDE     (1 << 5)    // velocita' e duplex presi dal phy
#define E1000_CTRL_SLU      (1 << 6)    // set link up: serve con il phy interno
#define E1000_CTRL_RST      (1 << 26)   // reset, torna a 0 da solo

// bit di RCTL
#define E1000_RCTL_EN       (1 << 1)    // ricezione accesa
#define E1000_RCTL_BAM      (1 << 15)   // accetta i broadcast
#define E1000_RCTL_SECRC    (1 << 26)   // toglie il crc dai frame ricevuti
// BSIZE (bit 17-16) a 00 con BSEX a 0: buffer da 2048 byte

// bit di TCTL
#define E1000_TCTL_EN       (1 << 1)        // trasmissione accesa
#define E1000_TCTL_PSP      (1 << 3)        // allunga i frame corti a 64 byte
#define E1000_TCTL_CT       (0x0F << 4)     // tentativi dopo una collisione, solo half duplex
#define E1000_TCTL_COLD     (0x40 << 12)    // distanza di collisione: 40h in full duplex

// TIPG: ipgt 10, ipgr1 10, ipgr2 10 (tabella del manuale in 14.5, rame)
#define E1000_TIPG_VALUE    (10 | (10 << 10) | (10 << 20))

// RAH: AV = indirizzo valido, la scheda accetta i frame per questo mac
#define E1000_RAH_AV        (1u << 31)

// status dei descrittori rx
#define E1000_RXD_DD        (1 << 0)    // la scheda ha riempito il descrittore
#define E1000_RXD_EOP       (1 << 1)    // ultimo pezzo del frame

// cmd e status dei descrittori tx
#define E1000_TXD_EOP       (1 << 0)    // ultimo pezzo del frame
#define E1000_TXD_IFCS      (1 << 1)    // la scheda aggiunge il crc
#define E1000_TXD_RS        (1 << 3)    // a invio finito la scheda scrive DD
#define E1000_TXD_DD        (1 << 0)    // status: inviato, descrittore libero

// RDLEN e TDLEN devono essere multipli di 128 byte, quindi 8 descrittori
#define E1000_NUM_RX_DESC   32
#define E1000_NUM_TX_DESC   8

// un buffer per descrittore, della misura scelta con RCTL.BSIZE
#define E1000_BUFFER_SIZE   2048


// descrittore rx legacy (16 byte): la scheda scrive length, status ed errors
typedef struct e1000_rx_desc {
    u64 addr;       // indirizzo fisico del buffer
    u16 length;
    u16 checksum;
    u8 status;
    u8 errors;
    u16 special;
} __attribute__((packed)) e1000_rx_desc_t;


// descrittore tx legacy (16 byte): il driver scrive addr, length e cmd
typedef struct e1000_tx_desc {
    u64 addr;       // indirizzo fisico del buffer
    u16 length;
    u8 cso;
    u8 cmd;
    u8 status;
    u8 css;
    u16 special;
} __attribute__((packed)) e1000_tx_desc_t;


typedef struct e1000_desc {
    u32 cur_rx;             // prossimo descrittore rx da leggere
    u32 cur_tx;             // prossimo descrittore tx da usare

    // la scheda legge e scrive gli anelli via dma: volatile e base allineata a 16 byte
    volatile e1000_rx_desc_t rx_desc[E1000_NUM_RX_DESC] __attribute__((aligned(16)));
    volatile e1000_tx_desc_t tx_desc[E1000_NUM_TX_DESC] __attribute__((aligned(16)));
    u8 rx_buffer[E1000_NUM_RX_DESC][E1000_BUFFER_SIZE] __attribute__((aligned(16)));
    u8 tx_buffer[E1000_NUM_TX_DESC][E1000_BUFFER_SIZE] __attribute__((aligned(16)));
} e1000_desc_t;


/*
* struct incapsulata da pci_device
* pci_device->priv = (void*) struct e1000_device
*/
typedef struct e1000_device {
    volatile u8* mmio;      // bar0: i registri sono memoria, non porte i/o
    u8 mac[6];
    e1000_desc_t desc;
} e1000_dev_t;


void init_e1000(struct pci_device*);
extern void init_e1000(struct pci_device*);

#endif
