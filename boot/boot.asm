bits 16
org 0x7C00

%ifndef KERNEL_SECTORS
    %define KERNEL_SECTORS 1
%endif

start:
    cli

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    mov [boot_drive], dl

    ; Загружаем ядро в 0x10000
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc disk_error

    ; A20
    in al, 0x92
    or al, 2
    and al, 0xFE
    out 0x92, al

    ; GDT
    lgdt [gdt_descriptor]

    ; Protected Mode
    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp 0x08:protected_mode

disk_error:
    mov ah, 0x0E
    mov al, 'E'
    int 0x10
    jmp $

align 4

dap:
    db 0x10
    db 0
    dw KERNEL_SECTORS
    dw 0
    dw 0x1000
    dq 1

boot_drive:
    db 0

; GDT
gdt_start:
    dq 0

; 32-bit code
gdt_code32:
    dq 0x00CF9A000000FFFF

; Data
gdt_data:
    dq 0x00CF92000000FFFF

; 64-bit code
gdt_code64:
    dq 0x00AF9A000000FFFF

gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start

; =================================
; 32-bit Protected Mode
; =================================

bits 32

protected_mode:
    mov ax, 0x10

    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov esp, 0x90000

    ; Очищаем 3 страницы под таблицы
    xor eax, eax
    mov edi, 0x70000
    mov ecx, 3072
    rep stosd

    ; PML4[0] -> PDPT
    mov dword [0x70000], 0x71003

    ; PDPT[0] -> PD
    mov dword [0x71000], 0x72003

    ; PD[0] -> 2 MiB identity mapping
    mov dword [0x72000], 0x83

    ; CR3
    mov eax, 0x70000
    mov cr3, eax

    ; Включаем PAE
    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax

    ; Включаем Long Mode в EFER
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr

    ; Включаем Paging
    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    ; Переходим в 64-bit
    jmp 0x18:long_mode

; =================================
; 64-bit Long Mode
; =================================

bits 64

long_mode:
    mov ax, 0x10

    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov rsp, 0x90000

    cld

    ; Запускаем ядро
    jmp 0x10000

times 510 - ($ - $$) db 0
dw 0xAA55