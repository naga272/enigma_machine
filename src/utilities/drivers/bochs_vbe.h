#ifndef BOCHS_VBE_H
#define BOCHS_VBE_H

#include "config.h"
#include "utilities/pci/pci.h"


void init_bochs_vbe(struct pci_device* gpu);

#endif
