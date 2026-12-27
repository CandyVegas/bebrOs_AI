ENTRY(_start)
SECTIONS {
    . = 0x40000000;
    __text_start = .;
    .text   : { *(.text.boot) *(.text*) }
    . = ALIGN(4096);
    __text_end = .;
    .rodata : { *(.rodata*) }
    . = ALIGN(4096);
    __rodata_end = .;
    __user_start = .;
    .user   : { *(.user.text) *(.user.rodata) }
    . = ALIGN(4096);
    __user_end = .;
    .data   : { *(.data*) }
    . = ALIGN(8);
    .bss    : {
        __bss_start = .;
        *(.bss*) *(COMMON)
        . = ALIGN(8);
        __bss_end = .;
    }
    . = ALIGN(16);
    . += 0x4000;
    stack_top = .;
    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
