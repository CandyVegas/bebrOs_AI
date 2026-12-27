ENTRY(_start)
SECTIONS {
    . = 0x80000000;
    .text : { *(.text.start) *(.text*) *(.rodata*) }
    /DISCARD/ : { *(.data*) *(.bss*) *(COMMON) *(.eh_frame*) *(.comment) *(.note*) }
}
