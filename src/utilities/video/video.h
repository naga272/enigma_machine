#ifndef VIDEO_H
#define VIDEO_H

/*

---------------------> asse x
|[C][P][P][P][P][P][P]
|[P][P][P][P][P][P][P]
|[P][P][P][P][P][P][P]
|[P][P][P][P][P][P][P]
v asse y

P = Celle schermo
C = posizione cursore

la posizione di C è data da terminal_row e terminal_col
*/

#include "config.h"
#include <stddef.h>
#include <stdint.h>
#include "utilities/idt/idt.h"
#include "utilities/memory/heap/malloc.h"


#define VGA_WIDTH   80
#define VGA_HEIGHT  100
#define NUM_SPACE_TAB 4


// numero di righe effettivamente visibili
#define VGA_ROWS 25


u16 set_char_terminal(uchar, char);
void terminal_put_char(i32, i32, uchar, char);
void terminal_writechar(uchar, char);
void print(const uchar*);
void panic(const uchar*, struct regs_t*);
void terminal_initialize(u8);

void print_hex(u32 val);
void print_num_hex_no_pad(u32 val);

void enable_cursor(u8 start_cursor, u8 end_cursor);
void render_time(void);

extern void gestisci_char_to_write(uchar);
extern void update_cursor_on_x_y_pos(u16, u16);

extern u8 flag_x_colour_shell;
extern uchar actual_color_terminal;
extern volatile u16 terminal_row;
extern volatile u16 terminal_col;


/*
test BOOK

---------------------> asse x
|[C][P][P][P][P][P][P]
|[P][P][P][P][P][P][P]
|[P][P][P][P][P][P][P]
|[P][P][P][P][P][P][P]
v asse y

P = Celle schermo
C = posizione cursore

la posizione di C è data da terminal_row e terminal_col

precedentemente ho realizzato questa struttura.
Quello che voglio fare e' creare questa struttura all'interno
di una "pagina", premendo ctrl + freccia sinistra/destra si cambia pagina shell
*/


typedef struct {
    u32 num_page;
    uchar celle[VGA_WIDTH * VGA_HEIGHT];

    // tiene traccia a quale riga del monitor sto scrivendo (max value VGA_HEIGHT)
    u16 terminal_row;
    // tiene traccia della colonna del monitor da dove sto scrivendo (max value VGA_WIDTH)
    u16 terminal_col;
} page_t;


typedef struct {
    page_t** pages;
    i32 tot_num_page;
    i32 actual_index;
} book_t;

void book_init(void);

#endif
