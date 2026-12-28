#include "utilities/memory/paging/paging.h"
#include "utilities/memory/heap/malloc.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione per il paging (di tipo identity mapped)");


static u32* current_directory = 0;
extern void set_message_x_panic(uchar* msg);


O3 ainline void init_page_table(u32* page_table, u32 offset, u8 flags)
{
    /* inizializza ogni voce puntata dalla page table */
    for (u32 i = 0; i < SIZE_PAGE_TABLE; i++)
        page_table[i] = (offset + (i * PAGING_SIZE_BLOCKS_ENTRY)) | flags;
}


O3 ainline struct paging_4gb_chunk* init_page_directory(u8 flags)
{
    /*
    *   inizializza la tabella per la directory page
    *   directory Page[1024] -> Page Table[1024] -> 4096 bytes 
    * ** */
    struct paging_4gb_chunk* chunk = kmalloc(sizeof(struct paging_4gb_chunk));

    u32* directory = kmalloc(sizeof(u32) * SIZE_PAGE_DIRECTORY);

    u32 offset = 0;

    for (u32 idx = 0; idx < SIZE_PAGE_DIRECTORY; idx++) {

        // creo una tabella per ogni entry di directory
        u32* page_table = kmalloc(sizeof(u32) * SIZE_PAGE_TABLE);

        // per ogni tabella creata devo assegnare 1024 blocchi
        init_page_table(page_table, offset, flags);

        offset += PAGING_SIZE_BLOCKS_ENTRY * SIZE_PAGE_TABLE;

        directory[idx] = (u32) page_table | flags | PAGING_IS_WRITEABLE;
    }

    chunk->directory_entry = directory;
    chunk->flags = flags;

    return chunk;
}


O3 u32* __get_paging_directory(struct paging_4gb_chunk* self)
{
    return self->directory_entry;
}


O3 void __switch_directory(struct paging_4gb_chunk* self)
{
    paging_load_directory(self->directory_entry);
    current_directory = self->directory_entry;
}


O3 void __del_paging_directory(struct paging_4gb_chunk* self)
{
    for (u32 idx = 0; idx < SIZE_PAGE_DIRECTORY; idx++) {
        u32 entry = self->directory_entry[idx];
        u32 *table = (u32*) (entry & 0xfffff000);
        kfree(table);
    }
    kfree(self->directory_entry);
    kfree(self);
}


O3 ainline i32 check_align_addr(u32 addr)
{
    return ((addr & 0xFFF) == 0)? 1 : 0;
}


O3 i32 __paging_map_set(struct paging_4gb_chunk* self, u32* virt, u32* phys, u8 flags)
{
    /*
    * 31        22 21        12 11          0
    * [ dir index ][ tbl index ][  offset   ]
    *    10 bit       10 bit       12 bit
    */

    // per debug faccio scattare panic(), poi sostituisco con -EINVARG
    if (!check_align_addr((u32) virt) || !check_align_addr((u32) phys))
        set_message_x_panic((uchar*) "Error while trying to do the paging_set");

    u32 dir_idx = (u32) virt >> 22;
    if (flags & PAGING_ACCESS_FROM_ALL)
        self->directory_entry[dir_idx] |= PAGING_ACCESS_FROM_ALL;

    u32 tbl_idx = ((u32) virt >> 12) & 0x3ff;
    u32* table = (u32*) (self->directory_entry[dir_idx] & 0xFFFFF000);

    table[tbl_idx] = (u32) phys | flags;
    return 0;
}


struct paging_4gb_chunk* paging_new_4gb(u8 flags)
{
    struct paging_4gb_chunk* chunk = init_page_directory(flags);

    if (!chunk)
        set_message_x_panic((uchar*) "init_page_directory fail");

    chunk->get_paging_directory = __get_paging_directory;
    chunk->set_map_page = __paging_map_set;
    chunk->switch_directory = __switch_directory;
    chunk->__del__ = __del_paging_directory;
    return chunk;
}
