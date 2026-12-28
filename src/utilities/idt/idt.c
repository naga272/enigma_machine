
/*
*   GESTIONE DEGLI INTERRUPT:
*   Quando si verifica un interrupt, il processore cerca la corrispondente voce nella IDT e chiama la funzione di gestione specificata.
*   Se viene premuto per esempio un tasto, viene triggerato l'interrupt 0x21, e il processore chiama int21h,
*   che a sua volta chiama int21h_handler per gestire l'evento.
*/

#include "config.h"

#include "utilities/video/video.h"
#include "utilities/stdlib/stdlib.h"

#include "utilities/idt/idt.h"
#include "utilities/idt/body_int/master/pit.h"
#include "utilities/drivers/rtc.h"
#include "utilities/idt/body_int/syscalls/syscall.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione del registro idtr, gestione interrupt e configurazione del pic");


#define PIC_ALLOW

extern struct tempo_t t;
struct idt_desc idt_descriptors[OS_TOTAL_INTERRUPTS];   // ogni elemento rappresenta un'interrupt
struct idtr_desc idtr_descriptor;                       // rappresenta il registro idtr (interrupt descriptor table register)


// usato in int20_handler per incrementare il flag t->rtc_dirty dopo n avvii del PIT
u8 ticks_int20_rtc = 0;


// usato per la gestione di eccezioni triggherate dalla cpu
u8 trigger_exception = 0;


uchar *ptr_map_error_msg;


uchar int0h_error_msg[]     = "Critical Error! Division by zero Exception";
uchar int2h_error_msg[]     = "Critical Error! Non Maskable Interrupt Exception";
uchar int3h_error_msg[]     = "Critical Error! Overlflow Interrupt Exception";
uchar int4h_error_msg[]     = "Critical Error! Overlflow Interrupt Exception";
uchar int12h_error_msg[]    = "Critical Error! Machine check Exception";
uchar int8h_error_msg[]     = "Critical Error! Double Fault Exception";
uchar intdh_error_msg[]     = "Critical Error! General Protection Fault";
uchar inteh_error_msg[]     = "Critical Error! Page Fault";


// indirizzo che ha causato l'ultimo page fault (cr2), mostrato da panic()
u32 cr2_before_disaster = 0;


struct regs_t val_reg_before_disaster;


void set_message_x_panic(uchar* msg)
{
    ptr_map_error_msg = msg;
    trigger_exception++;
}


O3 void no_interrupt_handler()
{
    /*
    *   Funzione che viene chiamata quando viene generato un interrupt non gestito.
    *   Invia un segnale di "End of Interrupt" (EOI) al PIC (Programmable Interrupt Controller)
    *   per indicare che l'interrupt è stato gestito.
    */
    EOI_MASTER;
}


O3 ainline void set_status_reg_before_disaster(struct regs_t *r)
{
    if (!trigger_exception)
        trigger_exception = 1;

    // save general register
    val_reg_before_disaster.edi = r->edi;
    val_reg_before_disaster.esi = r->esi;
    val_reg_before_disaster.ebp = r->ebp;
    val_reg_before_disaster.esp = r->esp;
    val_reg_before_disaster.ebx = r->ebx;
    val_reg_before_disaster.edx = r->edx;
    val_reg_before_disaster.ecx = r->ecx;
    val_reg_before_disaster.eax = r->eax;

    // segment register
    val_reg_before_disaster.gs = r->gs;
    val_reg_before_disaster.fs = r->fs;
    val_reg_before_disaster.es = r->es;
    val_reg_before_disaster.ds = r->ds;

    // informazioni inserite dall'handler manualmente
    val_reg_before_disaster.int_no = r->int_no;
    val_reg_before_disaster.err_code = r->err_code;
    val_reg_before_disaster.eip = r->eip;
    val_reg_before_disaster.cs = r->cs;
    val_reg_before_disaster.eflags = r->eflags;
}


/*
*   fault nel kernel senza rimedio (#DF, #GP, #PF)
*   non si fa iret perche' iretrieseguirebbe la stessa istruzione
*   e il fault ripartirebbe all'infinito.
*   si riattivano gli interrupt e si resta in hlt: e' il pit a disegnare la bsod
*   (int20h_handler -> do_pit -> panic)
**/
__noreturn void kernel_fault_stop(struct regs_t *r, uchar *msg)
{
    ptr_map_error_msg = msg;
    set_status_reg_before_disaster(r);

    enable_interrupts();
    while (1)
        asm volatile("hlt");
}


O3 void int0h_handler(struct regs_t *r)
{
    /*
    * Questo interrupt viene triggherato quando viene eseguita una divisione
    * per zero.
    * Prima di eseguire la DIV la cpu esegue dei controlli per verificare la validità
    * del divisore. Se vede che e' 0 viene triggherata una eccezione, andando
    * a chiamare così la funzione puntata dal puntatore in IDT[0]
    * */

    ptr_map_error_msg = int0h_error_msg;
    set_status_reg_before_disaster(r);
}


O3 void int1h_handler(struct regs_t *r)
{
    /*
    * Interrupt usato per il debug
    * */
    r->int_no = 1;
    set_status_reg_before_disaster(r);
}


O3 void int2h_handler(struct regs_t *r)
{
    /*
    *   Interrupt usato per NMI (Non Maskable Interrupt)
    *   Evento generato da hardware per eventi urgenti che non possono venire ignorati.
    * */
    r->int_no = 2;
    set_status_reg_before_disaster(r);
    ptr_map_error_msg = int2h_error_msg;
}


O3 void int3h_handler(struct regs_t *r)
{
    /*
    * Interrupt usato per casi di overflow
    * */
    r->int_no = 3;
    set_status_reg_before_disaster(r);
    ptr_map_error_msg = int3h_error_msg;
}


O3 void int4h_handler(struct regs_t *r)
{
    /*
    * Interrupt usato per Bound
    * */
    r->int_no = 4;
    set_status_reg_before_disaster(r);
}


O3 void int5h_handler(struct regs_t *r)
{
    /*
    * Interrupt usato per Invalid opcode
    * */
    r->int_no = 5;
    set_status_reg_before_disaster(r);
}


O3 void int6h_handler(struct regs_t *r)
{
    /*
    * Interrupt usato per Device not available
    * */
    r->int_no = 6;
    set_status_reg_before_disaster(r);
}


O3 void int7h_handler(struct regs_t *r)
{
    /*
    * Interrupt usato per Double fault
    * */
    r->int_no = 7;
    set_status_reg_before_disaster(r);
}


O3 void int8h_handler(struct regs_t *r)
{
    /*
    * Double fault: eccezione mentre la cpu ne gestiva un'altra
    * (il coprocessor segment overrun e' il 9)
    * */
    r->int_no = 8;
    kernel_fault_stop(r, int8h_error_msg);
}


O3 void int9h_handler(struct regs_t *r)
{
    r->int_no = 9;
    set_status_reg_before_disaster(r);
}


O3 void intah_handler(struct regs_t *r)
{
    r->int_no = 10;
    set_status_reg_before_disaster(r);
}


O3 void intbh_handler(struct regs_t *r)
{
    r->int_no = 11;
    set_status_reg_before_disaster(r);
}


O3 void intch_handler(struct regs_t *r)
{
    r->int_no = 12;
    set_status_reg_before_disaster(r);
}


O3 void intdh_handler(struct regs_t *r)
{
    r->int_no = 13;
    kernel_fault_stop(r, intdh_error_msg);
}


O3 void inteh_handler(struct regs_t *r)
{
    r->int_no = 14;

    // la cpu mette in cr2 l'indirizzo che ha causato il fault
    asm volatile("mov %%cr2, %0" : "=r"(cr2_before_disaster));

    kernel_fault_stop(r, inteh_error_msg);
}


O3 void intfh_handler(struct regs_t *r)
{
    r->int_no = 15;
    set_status_reg_before_disaster(r);
}


O3 void int10h_handler(struct regs_t *r)
{
    r->int_no = 16;
    set_status_reg_before_disaster(r);
}


O3 void int11h_handler(struct regs_t *r)
{
    r->int_no = 17;
    set_status_reg_before_disaster(r);
}


O3 void int12h_handler(struct regs_t *r)
{
    /*
    *   Machine Check
    *   Interruzione cpu creata da errori hardware gravi rilevati dal processore
    *   tipi di eventi errori:
    *   - di cache (l1, l2, l3)
    *   - bus
    *   - TLB non recuperabili
    *   - internal Core (execution Unit, register file)
    *   - ECC DRAM propagati alla cpu
    * * */
    r->int_no = 18;
    set_status_reg_before_disaster(r);
    ptr_map_error_msg = int12h_error_msg;
}


O3 void int13h_handler(struct regs_t *r)
{
    r->int_no = 19;
    set_status_reg_before_disaster(r);
}


O3 void int14h_handler(struct regs_t *r)
{
    r->int_no = 20;
    set_status_reg_before_disaster(r);
}


O3 void int15h_handler(struct regs_t *r)
{
    r->int_no = 21;
    set_status_reg_before_disaster(r);
}


O3 void int16h_handler(struct regs_t *r)
{
    r->int_no = 22;
    set_status_reg_before_disaster(r);
}


O3 void int17h_handler(struct regs_t *r)
{
    r->int_no = 23;
    set_status_reg_before_disaster(r);
}


O3 void int18h_handler(struct regs_t *r)
{
    r->int_no = 24;
    set_status_reg_before_disaster(r);
}


O3 void int19h_handler(struct regs_t *r)
{
    r->int_no = 25;
    set_status_reg_before_disaster(r);
}


O3 void int1ah_handler(struct regs_t *r)
{
    r->int_no = 26;
    set_status_reg_before_disaster(r);
}


O3 void int1bh_handler(struct regs_t *r)
{
    r->int_no = 27;
    set_status_reg_before_disaster(r);
}


O3 void int1ch_handler(struct regs_t *r)
{
    r->int_no = 28;
    set_status_reg_before_disaster(r);
}


O3 void int1dh_handler(struct regs_t *r)
{
    r->int_no = 29;
    set_status_reg_before_disaster(r);
}


O3 void int1eh_handler(struct regs_t *r)
{
    r->int_no = 30;
    set_status_reg_before_disaster(r);
}


O3 void int1fh_handler(struct regs_t *r)
{
    r->int_no = 31;
    set_status_reg_before_disaster(r);
}


u8 ticks_int20_pit = 0;
u8 is_first_rendering_bsod = 1;

/*
* pit_ticks: tick dall'avvio (50 ms l'uno), non si azzera mai.
*   serve ai timeout (attesa della reply arp) e al timestamp della cache arp
* entry_dict_arp_flag: segnale per eseguire una verifica su arp_table_cache
* volatile: le scrive l'interrupt, il resto del kernel le legge
*/
volatile u32 pit_ticks = 0;
volatile u8 entry_dict_arp_flag = 0;

// tick dell'ultima verifica, lo usa solo l'handler
static u32 last_arp_sweep = 0;

// ogni 1200 tick (60 * 20 = 60 secondi)
#define ARP_SWEEP_TICKS (60 * HZ)


O3 ainline void check_arp_status()
{
    // verifica della cache a ogni 60 sec
    if (pit_ticks - last_arp_sweep >= ARP_SWEEP_TICKS) {
        last_arp_sweep = pit_ticks;
        entry_dict_arp_flag = 1;
    }
}


O3 ainline void check_update_rtc_display()
{
    // ogni 50 ms * 20 = 1000 ms si aggiorna l'orario (vedi pit.h)
    if (ticks_int20_rtc >= 20) {
        set_rtc_dirty(&t, 1);
        ticks_int20_rtc = 0;
    }

    ticks_int20_rtc++;
}


O3 ainline void check_bsod()
{
    if (!trigger_exception)
        goto out;

    /*
    *   Questo invece serve per quando si deve chiamare la bsod,
    *   e' un delay necessario per cambiare i colori delle scritte con una frequenza piu bassa
    *   ogni 33,33ms * 2 si attiva do_pit() se e' avvenuta una exception della cpu
    */
    if (ticks_int20_pit < 2 && !is_first_rendering_bsod) {
        ticks_int20_pit++;
        goto out;
    }

    do_pit(ptr_map_error_msg, &val_reg_before_disaster);
    is_first_rendering_bsod = 0;
    ticks_int20_pit = 0;
out:
    return;
}


O3 void int20h_handler(struct regs_t* r)
{
    r->int_no = 32;
    /*
    Triggherata dal PIT, se è stato triggherata una eccezione dalla cpu
    esegue la funzione do_pit()
    */

    // il tempo passato e' pit_ticks - inizio
    pit_ticks++;
    check_arp_status();
    check_update_rtc_display();
    check_bsod();
    EOI_MASTER;
}


extern void gestisci_scancode_from_controller(u8);


O3 void int21h_handler(struct regs_t* r)
{
    r->int_no = 33;
    /*
    *   Funzione che gestisce l'interrupt 0x21 (tastiera).
    *   Quando viene premuto un tasto, questa funzione stampa un messaggio e invia un EOI al PIC.
    *
    *   Descrizione step by step:
    *   - un tasto viene premuto
    *   - la tastiera in base al tasto premuto genera un scancode che identifica quel tasto
    *   - lo manda al controller della tastiera
    *   - Il controller mette lo scancode all'interno di un buffer e alza il IRQ1 (sono linee hardware su
    *       cui vanno segnali elettrici, basso == inattivo, alto == richiesta di interrupt).
    *   - Dopo che ha alzato il PIC che sta continuando a monitorare le linee da IRQ0 a IRQ7 vede IRQ1 attiva,
    *       alza un altra linea che va da PIC a CPU (linea chiamata INTR) che indica che c'è un interrupt
    *       da eseguire.
    *   - La cpu sapendo che c'è un interrupt da eseguire, se sta facendo qualcosa la termina il prima possibile e poi si mette
    *     ad alzare un altro filo chiamato INTA.
    *   - Il pic vedendo alzato INTA capisce che la cpu vuole sapere quale interrupt è stato eseguito, così il PIC
    *       passa il vettore e gli passa anche il numero dell'interrupt (in questo caso 0x21)
    *   - La cpu va a leggersi il numero dell'interrupt, che e' stato associato a una funzione.
    *       Nel caso dell'21h viene chiamata appunto la funzione int21_handler()
    */

    /* insb(0x60)
    * la cpu si va a leggere dal buffer del controller della tastiera il char.
    * Se il buffer è stato svuotato completamente, il PIC abbassa IRQ#1.
    * NB: 0x60 è il gate per il buffer del controller, non del controlle (lui ha la gate 0x64)
    */

    u8 scancode = insb(0x60);

    // in input_keyboard.c
    gestisci_scancode_from_controller(scancode);
out:
    EOI_MASTER;
}


O3 void int22h_handler(struct regs_t* r)
{
    r->int_no = 34;
    EOI_MASTER;
}


O3 void int23h_handler(struct regs_t* r)
{
    r->int_no = 35;
    EOI_MASTER;
}


O3 void int24h_handler(struct regs_t* r)
{
    r->int_no = 36;
    EOI_MASTER;
}


O3 void int25h_handler(struct regs_t* r)
{
    r->int_no = 37;
    EOI_MASTER;
}


O3 void int26h_handler(struct regs_t* r)
{
    r->int_no = 38;
    EOI_MASTER;
}


O3 void int27h_handler(struct regs_t* r)
{
    r->int_no = 39;
    EOI_MASTER;
}


O3 void int28h_handler(struct regs_t* r)
{
    r->int_no = 40;
    // vado a disabilitare NMI mentre eseguo l'accesso
    outb(0x70, 0x80 | 0x0C);
    insb(0x71);

    EOI_SLAVE;
    EOI_MASTER;
}


O3 void int29h_handler(struct regs_t* r)
{
    r->int_no = 41;
    EOI_SLAVE;
    EOI_MASTER;
}


O3 void int2ah_handler(struct regs_t* r)
{
    r->int_no = 42;
    EOI_SLAVE;
    EOI_MASTER;
}


O3 void int2bh_handler(struct regs_t* r)
{
    r->int_no = 43;
    /*
    * Nel momento che si esegue l'istruzione:
    * "outl(rtl->io_base + TSD0, len);"
    *
    * la scheda di rete prende il controllo del bus di sistema,
    * copia i dati nel buffer e li spara sul cavo di rete
    *
    * Fatto queste operazioni, la scheda alza la linea irq#11 (2bh)
    * per dire che ha finito di inviare i pacchetti e che il buffer tx
    * e' di nuovo libero ed e' riutilizzabile
    *
    * Invece, quando un pacchetto entra dalla scheda di rete dall'esterno,
    * questo viene scritto nel buffer rx e alza l'irq#11 per dire che rx
    * contiene qualcosa.
    *
    * Bit 0
    * ROK (Receive OK)
    * È appena arrivato un pacchetto nel buffer RX!
    *
    * Bit 1
    * RER (Receive Error)
    * Errore durante la ricezione di un pacchetto.
    *
    * Bit 2
    * TOK (Transmit OK)
    * La scheda ha finito di inviare il tuo pacchetto!
    *
    * Bit 3
    * TER (Transmit Error)
    * Errore durante l'invio del pacchetto.
    *
    * Bit 4
    * RXOVW (Rx Overflow)
    * Il buffer di ricezione è pieno, si stanno perdendo dati.
    *
    * P.S: procedimento disabilitato nel driver,
    * non viene piu alzato questo irq, ma nella funzione del kernel main()
    * si verifica se effettivamente e' arrivato qualcosa
    *
    0xc000 = bar0 dell'rtl8139
    u16 status = insw(0xc000 + 0x3E);
    outw(0xc000 + 0x3E, status); // Reset dei flag sollevati
    if (status & (1 << 0)) ; // ROK (bit 0)
    if (status & (1 << 2)) ; // TOK (bit 2)
    */
    EOI_SLAVE;
    EOI_MASTER;
}


O3 void int2ch_handler(struct regs_t* r)
{
    r->int_no = 44;
    EOI_SLAVE;
    EOI_MASTER;
}


O3 void int2dh_handler(struct regs_t* r)
{
    r->int_no = 45;
    EOI_SLAVE;
    EOI_MASTER;
}


O3 void int2eh_handler(struct regs_t* r)
{
    r->int_no = 46;
    EOI_SLAVE;
    EOI_MASTER;
}


O3 void int2fh_handler(struct regs_t* r)
{
    r->int_no = 47;
    EOI_SLAVE;
    EOI_MASTER;
}


/* SYSCALLS FOR USER */
O3 i32 int80h_handler(struct regs_t *r)
{
    r->int_no = 80;
    return do_int80h(r);
}


O3 ainline void idt_set(int interrupt_no, void* address)
{
    /*
    *   @interrupt_no:  Numero dell'interrupt
    *   @address:       Puntatore a funzione che viene triggerato dopo un'evento
    */
    struct idt_desc* desc = &idt_descriptors[interrupt_no]; // rappresenta un singolo interrupt
    desc->offset_1  = (u32) address & 0x0000ffff;
    desc->selector  = KERNEL_CODE_SELECTOR;
    desc->zero      = 0x00;
    desc->type_attr = 0xEE;
    desc->offset_2  = (u32) address >> 16;
}


O3 ainline void set_default_int()
{
    for (int i = 0; i < OS_TOTAL_INTERRUPTS; i++)
        idt_set(i, no_interrupt);
}


O3 ainline void init_slave_pic()
{
    // per l'abilitazione dello slave:
    // https://github.com/szhou42/osdev/blob/master/src/kernel/drivers/pic.c
    /* Grazie mille a szhou42, senza di lui non ci sarei mai davvero arrivato. */
    #define PIC1            0x20
    #define PIC2            0xA0

    #define PIC1_DATA       PIC1 + 1
    #define PIC2_DATA       PIC2 + 1

    #define PIC1_COMMAND    PIC1
    #define PIC2_COMMAND    PIC2
    #define ICW1            0x11

    outb(PIC1_COMMAND, ICW1);
    outb(PIC2_COMMAND, ICW1);

    // ICW2, irq 0 to 7 is mapped to 0x20 to 0x27, irq 8 to F is mapped to 28 to 2F
    outb(PIC1_DATA, 0x20);
    outb(PIC2_DATA, 0x28);

    outb(PIC1_DATA, 0xFC); // abilita solo IRQ0 (timer) e IRQ1 (keyboard)
    outb(PIC2_DATA, 0xEE); // abilita IRQ8 + IRQ12
    // outb(PIC2_DATA, 0xEF); // abilita solo IRQ12 (mouse)

    // ICW4, set x86 mode
    outb(PIC1_DATA, 1);
    outb(PIC2_DATA, 1);

    // clear the mask register
    outb(PIC1_DATA, 0);
    outb(PIC2_DATA, 0);
}


O3 ainline void init_value_hardware()
{
#ifdef PIC_ALLOW
    init_slave_pic();
    init_hardware_rtc();     // configura tutto il RTC
    init_hardware_pit();
#endif
    idt_load(&idtr_descriptor);

    enable_interrupts();     // abilita IF globali
}


O3 __visible void idt_init()
{
    memset(idt_descriptors, 0, sizeof(idt_descriptors)); // azzero tutti i campi della tabella

    idtr_descriptor.limit   = sizeof(idt_descriptors) - 1;
    idtr_descriptor.base    = (u32) idt_descriptors;

    set_default_int();

    /* ECCEZIONI TRIGGHERATE DELLA CPU */
    idt_set(0x00, int0h);   // divisione per zero
    idt_set(0x01, int1h);   // debug
    idt_set(0x02, int2h);   // NMI
    idt_set(0x03, int3h);   // breackpoint
    idt_set(0x04, int4h);   // Overflow
    idt_set(0x05, int5h);   // Bound
    idt_set(0x06, int6h);   // Invalid opcode
    idt_set(0x07, int7h);   // Device not available
    idt_set(0x08, int8h);   // double fault
    idt_set(0x09, int9h);   // Coprocessor segment overrun
    idt_set(0x0a, intah);   // Invalid TSS
    idt_set(0x0b, intbh);   // Segment not present
    idt_set(0x0c, intch);   // Stack fault
    idt_set(0x0d, intdh);   // General Protection Fault
    idt_set(0x0e, inteh);   // Page fault
    idt_set(0x0f, intfh);   // disoccupato
    idt_set(0x10, int10h);   // x86 FPU error
    idt_set(0x11, int11h);   // Alignment check
    idt_set(0x12, int12h);   // Machine check
    idt_set(0x13, int13h);   // SIMD floating point
    idt_set(0x14, int14h);   // disoccupato
    idt_set(0x15, int15h);   // disoccupato
    idt_set(0x16, int16h);   // disoccupato
    idt_set(0x17, int17h);   // disoccupato
    idt_set(0x18, int18h);   // disoccupato
    idt_set(0x19, int19h);   // disoccupato
    idt_set(0x1a, int1ah);   // disoccupato
    idt_set(0x1b, int1bh);   // disoccupato
    idt_set(0x1c, int1ch);   // disoccupato
    idt_set(0x1d, int1dh);   // disoccupato
    idt_set(0x1e, int1eh);   // disoccupato
    idt_set(0x1f, int1fh);   // disoccupato

#ifdef PIC_ALLOW
    /* IRQ MASTER */
    idt_set(0x20, int20h);  // PIT timer
    idt_set(0x21, int21h);  // tastiera
    idt_set(0x22, int22h);  // collegamento verso lo slave
    idt_set(0x23, int23h);  // COM2 / COM4
    idt_set(0x24, int24h);  // COM1 / COM3
    idt_set(0x25, int25h);  // LPT / audio
    idt_set(0x26, int26h);  // floppy
    idt_set(0x27, int27h);  // spurious

    /* IRQ SLAVE */
    idt_set(0x28, int28h);  // RTC (orologio)
    idt_set(0x29, int29h);  // redirect to irq2 del master
    idt_set(0x2A, int2ah);  // libero
    idt_set(0x2B, int2bh);  // libero
    idt_set(0x2C, int2ch);  // mouse
    idt_set(0x2D, int2dh);  // FPU
    idt_set(0x2E, int2eh);  // IDE Primary
    idt_set(0x2F, int2fh);  // IDE Secondary
#endif
    idt_set(0x80, int80h);  // syscall

    init_value_hardware();
}
