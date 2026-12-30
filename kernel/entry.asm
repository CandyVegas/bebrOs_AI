bits 64

section .text.entry

global _start
extern kernel_main

_start:
    cli

    mov rsp, 0x90000
    and rsp, -16

    cld

    call kernel_main

.hang:
    hlt
    jmp .hang