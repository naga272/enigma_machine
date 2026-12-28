#define OS_X_QEMU
// #define DEBUG_BOOT

#include "kernel.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("Entry point del kernel");


extern void ethernet_recv(void);
static struct book* b;


O3 void init_shell(void)
{
    init_commands();
    uchar buf_config[512];

    disk_read_sector(SECTOR_CONFIG, 1, buf_config);

    uchar magic_num_disk[9];

    for (i8 i = 0; i < 9; i++)
        magic_num_disk[i] = buf_config[i];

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


O3 ainline void test_page_fault(void)
{
    *(volatile u32*) 0x100000 = 0xDEADBEEF;
}


O3 ainline void trigger_BsOD(void)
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


O3 ainline void test_net(void)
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


O3 ainline void main(void)
{
    CASE_CHAR_WRITTEN;

    check_arp_cache_status();
    ethernet_recv();
    render_time();
}


O3 ainline void test_components(void)
{
    test_int80h();
    test_net();
    /*
    === DIVISIONE PER ZERO TRIGGERA LA Blue Screen of the dead ===
    */
    // trigger_BsOD();
    // test_page_fault();
}


__noreturn asmlinkage void kernel_main(void)
{
    disable_interrupts();

    terminal_initialize(0x0F);

    tsc_calibrate();

    // init gdt
    TIME_REQ(gdt_init);

    // inizializzazione heap
    TIME_REQ(kheap_init);

    // inizializzazione idt + settings hardware components
    TIME_REQ(idt_init);

    // inizializzazione paging
    // (identity mapped, virt=phi_addr)
    TIME_REQ(kinit_paging);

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

    // inizializzazione gpu
    TIME_REQ(init_multimedia);

    // inizializzazione scheda di rete
    TIME_REQ(init_scheda_rete);

    // inizializzazione cache arp
    TIME_REQ(init_arp_table_cache);

    // inizializzazione comandi da terminale
    TIME_REQ(init_commands);

#ifdef DEBUG_BOOT
    // test_components();
    while (1)
        asm volatile("hlt");
#endif

    // inizializzazione shell
    init_shell();

    while (1) {
        main();
        asm volatile("hlt");
    }
}
