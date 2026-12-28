#include "config.h"

#include "utilities/video/kprintf.h"
#include "utilities/shell/command.h"
#include "utilities/patricia_tree/patricia_tree.h"
#include "utilities/memory/heap/malloc.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION("gestione comandi per la shell");


// argomenti del comando in esecuzione: quello che segue il primo spazio, "" se non ce ne sono
char* cmd_args = "";


O3 ainline void count_occurrence(size_t* num_occurence, char* string, size_t max_len_string, char pattern)
{
    for (size_t idx = 0; idx < max_len_string; idx++) {
        if (string[idx] == '\0') {
            (*num_occurence)++;
            return;
        }

        if (string[idx] == pattern)
            (*num_occurence)++;
    }
}


O3 ainline void parse_prompt(char* name_command, size_t* argc, char** argv, uchar* comm_to_exec)
{
    char* tmp_comm_to_exec = (char*) comm_to_exec;

    size_t tot_len_command = strlen(tmp_comm_to_exec);
    size_t len_command = strnlen_terminator(tmp_comm_to_exec, tot_len_command, ' ');

    name_command = kcalloc(len_command);
    if (!name_command) {
        kprintf("error data pool for name_command\n");
        argv = NULL;
        name_command = NULL;
    }

    memcpy(name_command, comm_to_exec, len_command);

    if (comm_to_exec[len_command - 1] == '\0') {
        argv = NULL;
        return;
    }

    // ora devo calcolare il numero di argomenti presenti per capire quanti ptr devo usare
    // sposto ptr al primo char dopo ' '
    comm_to_exec += len_command;
    size_t num_space = 1;

    count_occurrence(
        &num_space,
        (char*) comm_to_exec,
        tot_len_command - len_command,
        ' '
    );

    *argc = num_space;

    // numero ptr a stringhe
    argv = kcalloc(num_space);
    if (!argv)
        kprintf("error data pool for argv");
}


O3 ainline void free_argv(i32 argc, char** argv)
{
    for (size_t idx = 0; idx < argc; idx++)
        kfree(argv[idx]);
}


O3 u8 try_execute_comm(uchar* comm_to_execute)
{
    // char* name_command;
    // i32 argc = 0;
    // char** argv;

    // parse_prompt(name_command, &argc, argv, comm_to_execute);

    command_func_t func;

    // nome del comando fino al primo spazio, il resto va in cmd_args
    char* line = (char*) comm_to_execute;
    char name[32];
    size_t len = 0;

    while (line[len] && line[len] != ' ' && len < sizeof(name) - 1) {
        name[len] = line[len];
        len++;
    }
    name[len] = '\0';

    // nome troppo lungo: non e' un comando
    if (line[len] && line[len] != ' ')
        return 0;

    cmd_args = line + len;
    while (*cmd_args == ' ')
        cmd_args++;

    func = patricia_search(command_tree, name);

    if (func)
        return func();

    // kfree_argv(argc, argv);
    return 0;
}


O3 void init_commands(void)
{
    command_tree = create_node("");

    patricia_insert(command_tree, "CLS", cls);

    patricia_insert(command_tree, "REBOOT", reboot);

    patricia_insert(command_tree, "QUIT", power_off);

    patricia_insert(command_tree, "IFCONFIG", ifconfig);

    patricia_insert(command_tree, "RELOAD_TIME", reload_time);

    patricia_insert(command_tree, "GPUINFO", gpuinfo);

    patricia_insert(command_tree, "ARPTABLE", arptable);

    patricia_insert(command_tree, "PING", ping);

    patricia_insert(command_tree, "AUDIOINFO", audioinfo);

    patricia_insert(command_tree, "BEEP", beep);
}
