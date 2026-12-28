#ifndef PCI_H
#define PCI_H

#include "config.h"
#include "utilities/io/io.h"


#define CONFIG_ADDRESS 0xCF8
#define CONFIG_DATA 0xCFC
#define PCI_NONE 0xFFFF
#define PCI_SLOT_FREE(vendor) (vendor == PCI_NONE)

#define PCI_CLASS_UNKNOWN    0x00
#define PCI_CLASS_STORAGE    0x01
#define PCI_CLASS_NETWORK    0x02
#define PCI_CLASS_DISPLAY    0x03
#define PCI_CLASS_MULTIMEDIA 0x04
#define PCI_CLASS_BRIDGE     0x06

struct pci_bar {
    u64 addr;
    u8 type;   // 0 = MMIO, 1 = IO
    u8 is64;
};


/*
* al posto di scannerizzare tutto PCI ogni volta quando devo prendere
* un dispositivo, scansioni una volta sola e me lo metto da parte
*
* struct pci_device:
*  @bus -> quale bus del pci    // asse x
*  @slot -> idx device          // asse y
*  @func -> idx func device     // asse z
*
*  @vendor -> identificativo del produttore hardware
*  @device -> device id (modello specifico del dispositivo)
*  @class_code -> categoria generale hardware (nic)
*  @subclass -> sottocategoria specifica del dispositivo (ethernet controller, )
*  @priv -> ptr a struct con caratteristiche specifiche del device
*  @priv_method -> metodi usabili sul device
*/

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


struct virt_pci_dev {
    struct pci_device *dev;
    size_t tot_num_device;
};


/* pci controller device struct */
typedef struct virt_pci_dev pci_dev_list_t;


// liste dei device trovati, definite in pci.c
extern pci_dev_list_t* gpus;        // gpu
extern pci_dev_list_t* nics;        // network interface controller
extern pci_dev_list_t* massStocs;   // mass storage controller
extern pci_dev_list_t* mmcs;        // multimedial controllers
extern pci_dev_list_t* brcs;        // bridge controller


void search_all_device_pci(void);

#endif