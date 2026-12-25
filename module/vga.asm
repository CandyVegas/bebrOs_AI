cls_screen_func:
    mov edi, 0xB8000
    mov ecx, 80 * 25
    mov ax, 0x0720
    rep stosw
    ret

print_string:
    mov edi, 0xB8000
    mov ah, 0x0f
.loop:
    lodsb
    test al,al
    jz .done
    stosw
    jmp .loop
.done:
    ret
