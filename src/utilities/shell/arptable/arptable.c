#include "utilities/shell/arptable/arptable.h"
#include "utilities/video/kprintf.h"
#include "utilities/net/ethernet/arp/arp.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("comando ARPTABLE");


u8 arptable(void)
{
    karp_view_table();
    kprintf("\n>>> ");
    return 1;
}
