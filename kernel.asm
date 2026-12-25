bits 32
org 0x100000

kmain:
    call cls_screen_func
    mov esi , msg
    call print_string

.hang:
    hlt
    jmp .hang

msg db "Hello from BEBR.OS", 0
%include "module/vga.asm"