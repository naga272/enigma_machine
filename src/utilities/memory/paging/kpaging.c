#include "utilities/memory/paging/kpaging.h"

static struct paging_4gb_chunk *kernel_directory = 0;

extern char __start_text[], __end_rodata[];

#define PAGE_ALIGN_UP(x) (((u32) (x) + 0xFFF) & ~0xFFFu)


O3 ainline void paging_protect_kernel(struct paging_4gb_chunk* dir)
{
    // toglie rw a testo, stub asm e rodata: una scrittura diventa #PF
    u32 start = (u32) __start_text;
    u32 end = PAGE_ALIGN_UP(__end_rodata);

    for (u32 addr = start; addr < end; addr += PAGING_SIZE_BLOCKS_ENTRY)
        dir->set_map_page(dir, (u32*) addr, (u32*) addr, PAGING_IS_PRESENT);
}


O3 void kinit_paging(void)
{
    // paging identity mapped (virt = phi_addr)
    kernel_directory = paging_new_4gb(
        PAGING_IS_WRITEABLE | PAGING_IS_PRESENT | PAGING_ACCESS_FROM_ALL
    );
    paging_protect_kernel(kernel_directory);
    kernel_directory->switch_directory(kernel_directory);
    enable_paging();
}
