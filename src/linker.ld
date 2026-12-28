ENTRY(_start)
OUTPUT_FORMAT(binary)

/*
* .text: R-X -> istruzioni del kernel
*
*
*
*
*/

SECTIONS
{
    . = 1M;

    . = ALIGN(4096);
    __start_text = .;
    .text : ALIGN(4096)
    {
        *(.text)
        *(.text.*)
    }
    __end_text = .;

    . = ALIGN(4096);
    __start_asm = .;
    .asm : ALIGN(4096)
    {
        *(.asm)
    }
    __end_asm = .;

    . = ALIGN(4096);
    __start_rodata = .;
    .rodata : ALIGN(4096)
    {
        *(.rodata)
    }
    __end_rodata = .;

    . = ALIGN(4096);
    __init_begin = .;
    .init.data :
    {
        *(.init.data)
    }
    .init.text :
    {
        *(.init.text)
    }
    . = ALIGN(4096);
    __init_end = .;

    . = ALIGN(4096);
    __start_data = .;
    .data : ALIGN(4096)
    {
        *(.data)
    }
    __end_data = .;

    . = ALIGN(4096);
    __start_bss = .;
    .bss : ALIGN(4096)
    {
        *(COMMON)
        *(.bss)
    }
    __end_bss = .;

    . = ALIGN(4096);
    __start_modinfo = .;
    .modinfo : ALIGN(4096)
    {
        KEEP(*(.modinfo))
    }
    __end_modinfo = .;

    . = ALIGN(4096);
    __start_drivers = .;
    .drivers : ALIGN(4096)
    {
        KEEP(*(.drivers))
    }
    __end_drivers = .;

    . = ALIGN(4096);
    __start_initcall = .;
    .initcall : ALIGN(4096)
    {
        KEEP(*(.initcall))
    }
    __end_initcall = .;

    . = ALIGN(4096);
    __start_syscalls = .;
    .syscalls : ALIGN(4096)
    {
        KEEP(*(.syscalls))
    }
    __end_syscalls = .;
}
