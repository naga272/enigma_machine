#ifndef KERNEL_H
#define KERNEL_H

#include "config.h"

#include "utilities/klib.h"
#include "utilities/memory/memory.h"

#include "utilities/video/stdio.h"
#include "utilities/idt/interrupts.h"
#include "utilities/fs/fs.h"

#include "utilities/pci/pci.h"
#include "utilities/net/net.h"
#include "utilities/video/gpu.h"
#include "utilities/audio/audio.h"

#include "utilities/gdt/gdt.h"
#include "utilities/shell/command.h"
#include "utilities/setup/setup.h"
#include "utilities/book/book.h"
#include "utilities/time/time.h"


extern void test_int80h(void);

extern dict_t* arp_table_cache;

#define CASE_CHAR_WRITTEN                       \
    gestisci_char_to_write(tmp_char_container); \
    tmp_char_container = 0

#endif