
// definizione tastiera italiana standard QZERTY
#include "config.h"
#include "utilities/idt/body_int/master/input_keyboard.h"
#include "utilities/idt/body_int/master/keyboard_layer.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione e configurazione della tastiera");



uchar keyboard_map_QZERTY[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '\'', 141, '\b', '\t', /* 0x00 - 0x0F */
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', 138, '+', '\n', 0,             /* 0x10 - 0x1F */
    'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', 149, 133, 151, 0, '\\',             /* 0x20 - 0x2F */
    'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '-', 0, '*', 0, ' ', 0, 0, 0, 0, 0, /* 0x30 - 0x3F */
    0, 0, 0, 0, 0, 0, 0, '7', '8', '9', '-', '4', '5', '6', '+', '1',               /* 0x40 - 0x4F */
    '2', '3', '0', '.', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                         /* 0x50 - 0x5F */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,                                 /* 0x60 - 0x6F */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0                                  /* 0x70 - 0x7F */
};

// con lo shift premuto, solo i tasti che cambiano
uchar keyboard_map_QZERTY_shift[128] = {
    [0x02] = '!', [0x03] = '"', [0x04] = 156, [0x05] = '$', [0x06] = '%',
    [0x07] = '&', [0x08] = '/', [0x09] = '(', [0x0A] = ')', [0x0B] = '=',
    [0x0C] = '?', [0x0D] = '^', [0x1A] = 130, [0x1B] = '*', [0x27] = 135,
    [0x28] = 248, [0x33] = ';', [0x34] = ':', [0x35] = '_',
};

volatile uchar tmp_char_container;
volatile u8 new_char_written;

static volatile u8 extended = 0;


KB_FLAGS f_t = { 0 };


O3 ainline u8 gestisci_shift(u8 scancode)
{
    switch (scancode) {
        case SHIFT_LEFT_PRESS:    f_t.shiftleft  = 1; return 1;
        case SHIFT_LEFT_RELEASE:  f_t.shiftleft  = 0; return 1;
        case SHIFT_RIGHT_PRESS:   f_t.shiftright = 1; return 1;
        case SHIFT_RIGHT_RELEASE: f_t.shiftright = 0; return 1;
    }
    return 0;
}


O3 ainline u8 gestisci_special_case(u8 scancode)
{
    u8 is_extended = extended;   // E0 vale solo per lo scancode dopo
    extended = 0;

    if (!is_extended && gestisci_shift(scancode))
        return 1;

    if (extended && scancode == FRECCIA_SINISTRA) {
        if (f_t.ctrlleft)
            f_t.change_page_shell_left = 1;
        extended = 0;
        return 1;
    }

    if (extended && scancode == FRECCIA_DESTRA) {
        if (f_t.ctrlleft)
            f_t.change_page_shell_right = 1;

        extended = 0;
        return 1;
    }

    if (scancode == CTRL_LEFT_RELEASED) {
        extended = 0;
        f_t.ctrlleft = 0;
        return 1;
    }

    if (RELEASE_KEY(scancode))
        return 1;

    return 0;
}


void gestisci_scancode_from_controller(u8 scancode)
{
    if (scancode == 0xE0) {
        extended = 1;
        return;
    }

    if (gestisci_special_case(scancode))
        return;

    if (scancode == CTRL_LEFT_PRESS && !f_t.ctrlleft) {
        f_t.ctrlleft = 1;
        return;
    }

    // keyboard_map_<tipo tastiera> definita in enigma/keyboard.h (e' definito solo QZERTY)
    uchar c = 0;
    if (f_t.shiftleft || f_t.shiftright)
        c = keyboard_map_QZERTY_shift[scancode];

    if (!c)
        c = keyboard_map_QZERTY[scancode];

    tmp_char_container = c;

    if (tmp_char_container >= '0' && tmp_char_container <= '4')
        return;  // caso fase di setup

    if (tmp_char_container >= 'a' && tmp_char_container <= 'z')
        tmp_char_container -= 32;

    if (tmp_char_container >= 'A' && tmp_char_container <= 'Z')
        new_char_written = 1;
}
