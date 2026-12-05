#define OS_X_QEMU

#include "kernel.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("Entry point del kernel");


extern void ethernet_recv(void);


static struct paging_4gb_chunk *kernel_directory = 0;
static struct book* b;


O3 void init_shell()
{
    init_commands();
    uchar buf_config[512];

    disk_read_sector(SECTOR_CONFIG, 1, buf_config);

    uchar magic_num_disk[9];

    for (i8 i = 0; i < 9; i++)
        magic_num_disk[i] = buf_config[i];

    // non si sa mai
    magic_num_disk[8] = '\0';

    // combacia la firma? se si leggo i dati dal disco,
    // altrimenti eseguo il setup
    if (strcmp(magic_num_disk, magic_num_sec_config)) {
        do_config(buf_config);
        book_init();
        return;
    }

    init_setup(b);
    is_ended_setup++;
    book_init();
}


O3 ainline void trigger_BsOD()
{
    // 1 / 0 = panic()
    asm volatile (
        "xor %%edx, %%edx\n"
        "mov $1, %%eax\n"
        "div %%edx\n"
        :
        :
        : "eax", "edx"
    );
}


O3 ainline void check_arp_cache_status()
{
    // il pit alza il flag ogni 60 secondi: negli altri giri non c'e' niente da fare
    if (!entry_dict_arp_flag)
        return;

    entry_dict_arp_flag = 0;

    for (u32 idx = 0; idx < arp_table_cache->cap; idx++) {
        dict_slot_t* slot = &arp_table_cache->slots[idx];

        if (slot->status != DICT_STATUS_LOCK)
            continue;

        // dopo i 6 byte del mac c'e' il tick in cui l'abbiamo visto: serve il valore
        u32 last_seen;
        memcpy(&last_seen, slot->val + 6, 4);

        // eta' della voce (unsigned: giusta anche quando pit_ticks torna a 0)
        if (pit_ticks - last_seen >= ARP_TICKS_LIMIT_ENTRY)
            dict_del(arp_table_cache, slot->key);
    }
}


O3 ainline void test_net()
{
    // procedura per testare architettura TCP/IP
    u8 mac_out[6] = {0};

    kprintf(
        "risposta da arp_resolve() -> %i\n",
        arp_resolve(&netifs[0], ip_to_u32(10, 0, 2, 2), mac_out)
    );

    kprintf(
        "Mac ricevuto: %i:%i:%i:%i:%i:%i\n",
        mac_out[0], mac_out[1], mac_out[2],
        mac_out[3], mac_out[4], mac_out[5]
    );

    u8 icmp_echo[] = {
        0x08, 0x00, 0xF7, 0xFD,
        0x00, 0x01, 0x00, 0x01
    };

    kprintf(
        "ipv4_send -> %i\n>>> ",
        ipv4_send(
            ip_to_u32(10, 0, 2, 2),
            ICMP,
            icmp_echo,
            sizeof(icmp_echo)
        )
    );
}


O3 ainline void init_paging()
{
    // paging identity mapped (virt = phi_addr)
    kernel_directory = paging_new_4gb(
        PAGING_IS_WRITEABLE | PAGING_IS_PRESENT | PAGING_ACCESS_FROM_ALL
    );

    kernel_directory->switch_directory(kernel_directory);
}


O3 ainline void main()
{
    CASE_CHAR_WRITTEN;

    check_arp_cache_status();
    ethernet_recv();
    render_time();
}


void kernel_main()
{
    disable_interrupts();
    terminal_initialize(0x0F);

    tsc_calibrate();

    // init gdt
    TIME_REQ(gdt_init);

    // inizializzazione heap
    TIME_REQ(kheap_init);

    // inizializzazione paging (identity mapped, virt=phi_addr)
    TIME_REQ(init_paging);

    // inizializzazione idt + settings hardware components
    TIME_REQ(idt_init);

    // inizializzazione filesystem
    TIME_REQ(fs_init);

    // inizializzazione disk
    TIME_REQ(disk_search_and_init);

    // initialize dats nella struct @t
    TIME_REQ(rtc_get_time, &t);

    // inizializzazione pci
    TIME_REQ(search_all_device_pci);

    // inizializzazione gpu
    TIME_REQ(init_gpu);

    // inizializzazione scheda di rete
    TIME_REQ(init_scheda_rete);

    // inizializzazione cache arp
    TIME_REQ(init_arp_table_cache);

    // inizializzazione comandi da terminale
    TIME_REQ(init_commands);

#ifdef DEBUG_BOOT
    while (1)
        asm volatile("hlt");
#endif

    /*
    === DIVISIONE PER ZERO TRIGGERA LA Blue Screen of the dead ===
    */
    // trigger_BsOD();

    // inizializzazione shell
    init_shell();
    // test_int80h();

    // test_net();

    while (1) {
        main();
        asm volatile("hlt");
    }
}
