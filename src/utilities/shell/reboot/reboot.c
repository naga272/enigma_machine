#include "utilities/shell/reboot/reboot.h"
#include "utilities/io/io.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("comando REBOOT");


u8 reboot(void)
{
    /*
    *   Uso il controller della tastiera per forzare il riavvio hardware della cpu
    *   - 0x64 e' la porta per il controller della tastiera
    *   - 0xFE e' il comando Pulse Output Line. 
    *       Questo comando abbassa la linea RESET della cpu.
    *       La cpu ricevendo il segnale di reset ricomincia da zero,
    * ** */
    outb(0x64, 0xFE);
    return 1;
}
