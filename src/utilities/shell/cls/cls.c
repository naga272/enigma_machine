#include "utilities/shell/cls/cls.h"
#include "utilities/video/video.h"

MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("comando CLS");


u8 cls(void)
{
    terminal_initialize(actual_color_terminal);
    print((uchar*) ">>> ");
    return 1;
}
