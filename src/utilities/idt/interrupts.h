#ifndef INTERRUPTS_H
#define INTERRUPTS_H

// ombrello: solo include, nessun header qui sotto deve includerlo
// interrupt: idt, pic master (pit, tastiera), pic slave (rtc), syscall
#include "utilities/idt/idt.h"
#include "utilities/idt/body_int/master/pit.h"
#include "utilities/idt/body_int/master/input_keyboard.h"
#include "utilities/idt/body_int/master/keyboard_layer.h"
#include "utilities/idt/body_int/syscalls/syscall.h"

#endif
