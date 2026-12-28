#ifndef COMMAND_H
#define COMMAND_H

#include "utilities/string/string.h"

#include "utilities/shell/reboot/reboot.h"
#include "utilities/shell/quit/quit.h"
#include "utilities/shell/cls/cls.h"
#include "utilities/shell/ifconfig/ifconfig.h"
#include "utilities/shell/gpuinfo/gpuinfo.h"
#include "utilities/shell/reload_time/reload_time.h"
#include "utilities/shell/arptable/arptable.h"
#include "utilities/shell/ping/ping.h"
#include "utilities/shell/audioinfo/audioinfo.h"
#include "utilities/shell/beep/beep.h"

// argomenti del comando in esecuzione (definita in command.c)
extern char* cmd_args;


u8 try_execute_comm(uchar*);

void init_commands(void);

typedef struct shell_command {
    char* name;
    u8 (*handler)();
    char* help;
} shell_command_t;


#endif
