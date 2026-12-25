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
    sti

    ; Читаем ядро с диска (LBA 1) прямо в память 0x1000:0x0000 (физ. адрес 0x10000)
    ; Максимум до ~576 КБ (до адреса 0x9FFFF) за один вызов!
    mov word [dap_count], KERNEL_SECTORS
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc disk_error

    ; Включаем линию A20
    in al, 0x92
    or al, 2
    and al, 0xFE
    out 0x92, al

    ; Переходим в 32-битный защищенный режим
    cli
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:init_32bit

disk_error:
    mov ah, 0x0E
    mov al, 'E'
    int 0x10
    jmp $

align 4
dap:
    db 0x10                 ; Размер пакета (16 байт)
    db 0                    ; Резерв
dap_count:
    dw 1                    ; Кол-во секторов (подставится из KERNEL_SECTORS)
    dw 0x0000               ; Смещение буфера (0x0000)
    dw 0x1000               ; Сегмент буфера (0x1000 -> адрес 0x10000)
dap_lba:
    dq 1                    ; Начальный сектор (1-й после загрузочного)

gdt_start:
    dq 0x0
gdt_code:
    dw 0xFFFF, 0x0000
    db 0x00, 10011010b, 11001111b, 0x00
gdt_data:
    dw 0xFFFF, 0x0000
    db 0x00, 10010010b, 11001111b, 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start

boot_drive db 0

bits 32
init_32bit:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000

    ; Копируем ядро из 0x10000 в 0x100000 (1 МБ) уже в чистом 32-битном режиме
    cld
    mov esi, 0x10000
    mov edi, 0x100000
    mov ecx, KERNEL_SECTORS * 128   ; 1 сектор = 512 байт = 128 двойных слов (dword)
    rep movsd

    ; Прыгаем в ядро!
    jmp 0x100000

times 510 - ($ - $$) db 0
dw 0xAA55
