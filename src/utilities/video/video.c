
#include "config.h"

#include "utilities/io/io.h"
#include "utilities/stdlib/stdlib.h"
#include "utilities/memory/heap/malloc.h"
#include "utilities/idt/body_int/master/keyboard_layer.h"

#include "utilities/video/video.h"
#include "utilities/shell/command.h"
#include "utilities/drivers/rtc.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione schermo con vga controller");


extern void* memmove(void *dest, const void *src, u32 n);
extern uchar core_enigma(uchar);
extern KB_FLAGS f_t;


uchar buffer_line_cmd[SIZE_COMMAND_SHELL];
size_t idx_buff = 0;
u8 is_ended_setup = 0;


book_t* book_shell = NULL;


// default colore dei caratteri del terminale (in futuro potrebbe cambiare il colore in base alle situazioni)
uchar actual_color_terminal = VERDE_CHIARO;
volatile u16 terminal_row    = 0;  // tiene traccia a quale riga del monitor sto scrivendo (max value VGA_HEIGHT)
volatile u16 terminal_col    = 0;  // tiene traccia della colonna del monitor da dove sto scrivendo (max value VGA_WIDTH)
u16* video_mem               = 0;
u8 panic_init = 0;


static uchar* panic_face = (uchar*) "\n\
\t\t\tOh no! Critical error!\n\
         ________________________________\n\
        (                                (\n\
      :(                                  ):(\n\
    :(                                      ):(\n\
  :(            XXXX         XXXX             ):(\n\
:(              XXXX         XXXX              ):(\n\
:(                                              ):(\n\
:(                                              ):(\n\
:(                                              ):(\n\
  :(            -----------------             ):(\n\
    :(                                      ):(\n\
      :(                                 ):(\n\
        :(_______________________________(\n\
        \n\
";


static uchar giorni_settimana[8][4] = {
    /* A quanto pare l'rtc ha un suo modo di tenere la conta dei giorni:
        sunday = 1
        monday = 2
        tuesday = 3
        wednesday = 4
        etc ...
    */
    "",
    "SUN",
    "MON",
    "TUE",
    "WED",
    "THU",
    "FRI",
    "SAT",
};


// struct che contiene .sec, .min, .ore, .giorno, mese, anno
struct tempo_t t;
/*
formattazione orario in prima riga
"ddd:MM:yyyy hh:mm:ss"
*/

uchar time_formatted[22];
// usato in modo provvisorio per aggiornare il timer
// (finche non capisco il problema in IRQ#8)


O3 void enable_cursor(u8 start_cursor, u8 end_cursor)
{
	outb(0x3d4, 0x0a);
    outb(0x3d5, (insb(0x3d5) & 0xc0) | start_cursor);

	outb(0x3d4, 0x08);
    outb(0x3d5, (insb(0x3d5) & 0xe0) | end_cursor);
}


O3 void disable_cursor()
{
	outb(0x3d5, 0x0A);
	outb(0x3d4, 0x20);
}


void ainline delay(volatile u32 count)
{
    /*
    * @count: indica il "timer"
    */
    while (count--)
        asm volatile("nop");
}


O3 u16 set_char_terminal(uchar c, char color)
{
    /*
    *   abbiamo un unsigned int a 16 bit.
    *   color va a occupare gli 8 bit piu' significativi,
    *   c invece va a occupare gli 8 bit meno significativi.
    *   in questo modo posso passare il colore + carattere a 0xb8000 con una sola chiamata
    */
    return (color << 8) | c;
}


O3 void terminal_put_char(i32 x, i32 y, uchar c, char color)
{
    /*
    *   Stampa un carattere c di colore color alla colonna x della riga y del monitor
    * Argv:
    *   - x:        colonna schermo
    *   - y:        row schermo
    *   - c:        carattere da stampare
    *   - color:   colore del carattere
    */
    video_mem[(y * VGA_WIDTH) + x] = set_char_terminal(c, color);
}


O3 ainline void vga_update_cursor(void)
{
    u16 pos = terminal_row * VGA_WIDTH + terminal_col;
    outb(0x3d4, 0x0f);
    outb(0x3d5, (u8) (pos & 0xff));

    outb(0x3d4, 0x0e);
    outb(0x3d5, (u8) ((pos >> 8) & 0xff));
}


O3 void update_cursor_on_x_y_pos(u16 y, u16 x)
{
    u16 pos = y * VGA_WIDTH + x;
    outb(0x3d4, 0x0f);
    outb(0x3d5, (u8) (pos & 0xff));

    outb(0x3d4, 0x0e);
    outb(0x3d5, (u8) ((pos >> 8) & 0xff));
}


O3 ainline void go_start_line(void)
{
    terminal_col = 0;
}


O3 ainline void scroll_up(void)
{
    // la riga 0 e' dell'orologio: le righe 2..24 salgono di una
    memmove(
        video_mem + VGA_WIDTH,
        video_mem + 2 * VGA_WIDTH,
        (VGA_ROWS - 2) * VGA_WIDTH * sizeof(u16)
    );

    // l'ultima riga si svuota
    for (u32 x = 0; x < VGA_WIDTH; x++)
        terminal_put_char(x, VGA_ROWS - 1, ' ', actual_color_terminal);
}


O3 ainline void write_new_line(void)
{
    terminal_row++;
    if (terminal_row >= VGA_ROWS) {
        scroll_up();
        terminal_row = VGA_ROWS - 1;
    }

    go_start_line();
}


O3 ainline void write_tab(uchar c, char color)
{
    u8 num_spaces_x_tab = NUM_SPACE_TAB - terminal_col % NUM_SPACE_TAB;
    for (u8 i = 0; i != num_spaces_x_tab; i++)
        terminal_put_char(terminal_col + i, terminal_row, ' ', color);

    terminal_col += num_spaces_x_tab;
}


O3 ainline void do_backspace(uchar color)
{
    if (idx_buff == 0 && is_ended_setup)
        return;

    if (is_ended_setup) {
        idx_buff--;
        buffer_line_cmd[idx_buff] = 0;
    }

    terminal_col--;
    terminal_writechar(' ', actual_color_terminal);
    terminal_col--;
    // print((uchar*) buffer_line_cmd);
    vga_update_cursor();
}


O3 ainline void write_char(uchar c, char color)
{
    terminal_put_char(terminal_col, terminal_row, c, color);
    terminal_col++;

    if (terminal_col == VGA_WIDTH)
        write_new_line();
}


O3 void terminal_writechar(uchar c, char color)
{
    /*
    *   A differenza di terminal_put_char non posso decidere in quale colonna / riga mettere un carattere
    */

    switch (c) {
        case '\r':
            go_start_line();
            break;
        case '\n':
            write_new_line();
            break;
        case '\t':
            write_tab(c, color);
            break;
        case '\b':
            do_backspace(color);
            break;
        default:
            write_char(c, color);
            break;
    }

    if (terminal_row >= VGA_HEIGHT - 1) {
        terminal_initialize(actual_color_terminal);
        terminal_row = 1;
        terminal_col = 1;
    }

    vga_update_cursor();
}


O3 void print(const uchar* string)
{
    /*
    * Stampa in output una stringa
    */
    for (size_t i = 0; string[i] != '\0'; i++)
        terminal_writechar(string[i], actual_color_terminal);
}


void print_hex(u32 val)
{
    // "0x" + 8 cifre + '\0'
    uchar hex[11];
    hex[0] = '0';
    hex[1] = 'x';

    for (int i = 0; i < 8; i++) {
        u8 nibble = (val >> (28 - i * 4)) & 0xF;
        if (nibble < 10)
            hex[2 + i] = '0' + nibble;
        else
            hex[2 + i] = 'A' + (nibble - 10);
    }
    hex[10] = '\0';
    print(hex);
}


void print_num_hex_no_pad(u32 val)
{
    // 10 cifre + '\0'
    uchar hex[11];
    hex[0] = '0';
    hex[1] = '0';

    for (i32 i = 0; i < 10; i++) {
        u8 nibble = (val >> (28 - i * 4)) & 0xF;

        if (nibble < 10)
            hex[2 + i] = '0' + nibble;
        else
            hex[2 + i] = 'A' + (nibble - 10);
    }
    hex[10] = '\0';
    uchar* ptr = hex;

    // salto gli zeri in eccesso
    while (*ptr == '0')
        ptr++;

    print(ptr);
}


O3 void panic(const uchar* msg, struct regs_t* status_reg)
{
    /*
    * In un os normale, la panic foo deve avviarsi solo quando le cose stanno andando
    * davvero troppo male e che quindi si vuole costringere l'utente a eseguire un riavvio
    * o a spegnere e riaccendere dal tasto fisico.
    * In questo os viene triggerata solo se viene eseguita una divisione per 0.
    * Se succede, disabilita tutti gli interrupt e mostra
    * la schermata BSoD
    * */

    if (!panic_init) {
        terminal_initialize(BG_BLU_C_WHITE);
        panic_init++;
    }

    terminal_col = 0;
    terminal_row = 0;

    // show a message that explain what happened
    print(msg);

    // show panic face
    print(panic_face);

    // show status register
    print((uchar*) "eax=");
    print_hex(status_reg->eax);
    print((uchar*) "\t");

    print((uchar*) "ebx=");
    print_hex(status_reg->ebx);
    print((uchar*) "\t");

    print((uchar*) "ecx=");
    print_hex(status_reg->ecx);
    print((uchar*) "\t");

    print((uchar*) "edx=");
    print_hex(status_reg->edx);
    print((uchar*) "\n");

    print((uchar*) "edi=");
    print_hex(status_reg->edi);
    print((uchar*) "\t");

    print((uchar*) "esi=");
    print_hex(status_reg->esi);
    print((uchar*) "\t");

    print((uchar*) "ebp=");
    print_hex(status_reg->ebp);
    print((uchar*) "\t");

    print((uchar*) "esp=");
    print_hex(status_reg->esp);
    print((uchar*) "\n");

    print((uchar*) "eflags=");
    print_hex(status_reg->eflags);
    print((uchar*) "\t");

    print((uchar*) "eip=");
    print_hex(status_reg->eip);
    print((uchar*) "\t");

    print((uchar*) "cs=");
    print_hex(status_reg->cs);
    print((uchar*) "\t");

    print((uchar*) "intno=");
    print_hex(status_reg->int_no);
    print((uchar*) "\n");

    print((uchar*) "err=");
    print_hex(status_reg->err_code);

    // solo il page fault scrive cr2
    if (status_reg->int_no == 14) {
        print((uchar*) "\t");
        print((uchar*) "cr2=");
        print_hex(cr2_before_disaster);
    }

    disable_cursor();
}


u8 first_rendering = 1;
O3 void render_time(void)
{
    if (!t.rtc_dirty && !first_rendering)
        return;

    t.sec++;

    if (t.sec == 60) {
        t.min++;
        t.sec = 0;
    }

    if (t.min == 60) {
        t.min = 0;
        t.ore++;
    }

    // per evitare troppi casini, tanto capita una sola volta in 24h
    if (t.ore == 24)
        rtc_get_time(&t);

    u8 tmp_terminal_col = terminal_col;
    u8 tmp_terminal_row = terminal_row;

    terminal_col = VGA_WIDTH - SIZEOFARR(time_formatted);
    terminal_row = 0;

    time_formatted[0] = giorni_settimana[t.giorno_sett][0];
    time_formatted[1] = giorni_settimana[t.giorno_sett][1];
    time_formatted[2] = giorni_settimana[t.giorno_sett][2];
    time_formatted[3] = ' ';

    time_formatted[4] = '0' + (t.giorno_mese / 10);
    time_formatted[5] = '0' + (t.giorno_mese % 10);
    time_formatted[6] = '/';

    time_formatted[7] = '0' + (t.mese / 10);
    time_formatted[8] = '0' + (t.mese % 10);
    time_formatted[9] = '/';

    time_formatted[10] = '0' + (t.anno / 10);
    time_formatted[11] = '0' + (t.anno % 10);
    time_formatted[12] = ' ';

    time_formatted[13] = '0' + (t.ore / 10);
    time_formatted[14] = '0' + (t.ore % 10);
    time_formatted[15] = ':';

    time_formatted[16] = '0' + (t.min / 10);
    time_formatted[17] = '0' + (t.min % 10);
    time_formatted[18] = ':';

    time_formatted[19] = '0' + (t.sec / 10);
    time_formatted[20] = '0' + (t.sec % 10);
    time_formatted[21] = '\0';

    print((uchar*) time_formatted);

    terminal_row = tmp_terminal_row;
    terminal_col = tmp_terminal_col;

    // riporto il curose nella posizion e attuale
    update_cursor_on_x_y_pos(terminal_row, terminal_col);

    // resetto il flag
    set_rtc_dirty(&t, 0);
    first_rendering = 0;
}


O3 void terminal_initialize(u8 colore)
{
    /*
    *   Funzione usata all'interno di kernel.c nella funzione kernel_main.
    *   setta lo screen col colore nero
    **/
    enable_cursor((u8) 0, (u8) 0);
    video_mem = (u16*) (0xb8000);
    actual_color_terminal = colore;

    for (u32 y = 0; y < VGA_HEIGHT; y++)
        for (u32 x = 0; x < VGA_WIDTH; x++)
            terminal_put_char(x, y, ' ', colore);

    terminal_row = 1;
    terminal_col = 0;

    memset(buffer_line_cmd, 0, SIZE_COMMAND_SHELL);
    idx_buff = 0;
    enable_cursor((u8) 1, (u8) 0);
}


O3 void clean_bff_cmd_line(void)
{
    memset(buffer_line_cmd, 0, idx_buff);
    idx_buff = 0;
}


O3 ainline void start_encryption(void)
{
    terminal_writechar('\n', actual_color_terminal);

    for (size_t i = 0; buffer_line_cmd[i] != 0; i++)
        terminal_writechar(core_enigma(buffer_line_cmd[i]), actual_color_terminal);

    clean_bff_cmd_line();
    print((uchar*) "\n>>> ");
}


O3 void display_new_page(page_t* page)
{
    for (size_t idx = 0; idx < VGA_WIDTH * VGA_HEIGHT; idx++)
        gestisci_char_to_write(page->celle[idx]);
}


O3 ainline void create_new_page(book_t* book_shell)
{
    // un puntatore in piu' per la nuova pagina
    book_shell->pages = krealloc(
        book_shell->pages,
        book_shell->tot_num_page * sizeof(page_t*),
        (book_shell->tot_num_page + 1) * sizeof(page_t*)
    );

    if (!book_shell->pages)
        set_message_x_panic((uchar*) "error realloc create_new_page\n");

    book_shell->pages[book_shell->tot_num_page] = kcalloc(sizeof(page_t));
    book_shell->tot_num_page++;
}


O3 ainline void change_page_shell_inc(void)
{
    if (book_shell->actual_index + 1 == book_shell->tot_num_page) {
        create_new_page(book_shell);
    }
    book_shell->actual_index++;
    display_new_page(book_shell->pages[book_shell->actual_index]);
}


O3 ainline void change_page_shell_dec(void)
{
    if (book_shell->actual_index == 0)
        book_shell->actual_index = book_shell->tot_num_page - 1;
    else
        book_shell->actual_index--;

    f_t.change_page_shell_left = 0;
    f_t.change_page_shell_right = 0;
    display_new_page(book_shell->pages[book_shell->actual_index]);
}


O3 ainline void check_status_kb_flags_t(void)
{
    if (f_t.change_page_shell_left) {
        change_page_shell_dec();
    }

    if (f_t.change_page_shell_right) {
        change_page_shell_inc();
    }

    f_t.change_page_shell_left = 0;
    f_t.change_page_shell_right = 0;
}


O3 void gestisci_char_to_write(uchar tmp_char_container)
{
    check_status_kb_flags_t();

    if (!tmp_char_container)
        return;

    if (CHAR_BACKSPACE(tmp_char_container)) {
        do_backspace(tmp_char_container);
        return;
    }

    if (CHAR_END_PHRASE(tmp_char_container)) {
        if (is_ended_setup) {
            if (!try_execute_comm(buffer_line_cmd)) 
                start_encryption();
            else
                clean_bff_cmd_line();
        }
        return;
    }

    terminal_writechar(tmp_char_container, actual_color_terminal);

    if (is_ended_setup) {
        buffer_line_cmd[idx_buff] = tmp_char_container;
        idx_buff++;
    }
}


O3 void book_init(void)
{
    // creazione libro
    book_shell = kcalloc(sizeof(book_t));

    if (!book_shell)
        set_message_x_panic((uchar*) "Impossibile creare il libro per la shell\n");

    book_shell->tot_num_page = 1;

    // creazione dei ptr alle pagine
    book_shell->pages = kmalloc(sizeof(page_t*) * book_shell->tot_num_page);
    if (!book_shell->pages)
        set_message_x_panic((uchar*) "Impossibile creare i ptr per le pagine del libro\n");

    for (size_t idx = 0; idx != book_shell->tot_num_page; idx++) {
        book_shell->pages[idx] = kcalloc(sizeof(page_t));
        book_shell->pages[idx]->num_page = idx;
    }

    display_new_page(book_shell->pages[0]);
}
