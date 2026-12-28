#include "utilities/shell/quit/quit.h"
#include "utilities/io/io.h"

#define OS_X_QEMU


#if defined(OS_X_QEMU) && defined(OS_X_XBOCHS) && defined(OS_X_X86)
    #error, "impossibile definire OS_X_QEMU, OS_X_XBOCHS, OS_X_X86 insieme"
#endif

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("comando QUIT");


u8 power_off(void)
{
#ifdef OS_X_QEMU
    /* 
    *   uso una porta specifica che viene intercettata da qemu,
    *   che vedendo il valore 0x2000 capisce che deve spegnere la macchina
    */
    // :D
    outw(0x604, 0x2000);
#endif

#ifdef OS_X_XBOCHS
    // :D
    outw(0xB004, 0x2000);
#endif

#ifdef OS_X_VBOX
    outw(0x4004, 0x3400);
#endif

#ifdef OS_X_X86
    // >_<
#endif
    return 1;
}
