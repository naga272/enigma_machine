#include "utilities/shell/reload_time/reload_time.h"
#include "utilities/video/kprintf.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("comando RELOAD_TIME");


u8 reload_time(void)
{
    kprintf("Hello, sono in reload_time\n");
    return 1;
}
