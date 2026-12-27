.section .text.boot
.global _start
_start:
    ldr x0, =stack_top
    mov sp, x0

    ldr x0, =vectors
    msr vbar_el1, x0
    isb

    ldr x0, =__bss_start
    ldr x1, =__bss_end
1:  cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b

2:  bl kmain
3:  wfe
    b 3b

.macro ventry n
    .balign 0x80
    mov x0, #\n
    b exc_common
.endm

.macro save_frame
    sub sp, sp, #272
    stp x0,  x1,  [sp, #0]
    stp x2,  x3,  [sp, #16]
    stp x4,  x5,  [sp, #32]
    stp x6,  x7,  [sp, #48]
    stp x8,  x9,  [sp, #64]
    stp x10, x11, [sp, #80]
    stp x12, x13, [sp, #96]
    stp x14, x15, [sp, #112]
    stp x16, x17, [sp, #128]
    stp x18, x19, [sp, #144]
    stp x20, x21, [sp, #160]
    stp x22, x23, [sp, #176]
    stp x24, x25, [sp, #192]
    stp x26, x27, [sp, #208]
    stp x28, x29, [sp, #224]
    mrs x0, elr_el1
    mrs x1, spsr_el1
    mrs x2, sp_el0
    stp x30, x0, [sp, #240]
    stp x1,  x2, [sp, #256]
.endm

.macro restore_frame
    ldp x1,  x2, [sp, #256]
    ldp x30, x0, [sp, #240]
    msr elr_el1, x0
    msr spsr_el1, x1
    msr sp_el0, x2
    ldp x28, x29, [sp, #224]
    ldp x26, x27, [sp, #208]
    ldp x24, x25, [sp, #192]
    ldp x22, x23, [sp, #176]
    ldp x20, x21, [sp, #160]
    ldp x18, x19, [sp, #144]
    ldp x16, x17, [sp, #128]
    ldp x14, x15, [sp, #112]
    ldp x12, x13, [sp, #96]
    ldp x10, x11, [sp, #80]
    ldp x8,  x9,  [sp, #64]
    ldp x6,  x7,  [sp, #48]
    ldp x4,  x5,  [sp, #32]
    ldp x2,  x3,  [sp, #16]
    ldp x0,  x1,  [sp, #0]
    add sp, sp, #272
.endm

.section .text.vectors, "ax"
.balign 0x800
vectors:
    ventry 0
    ventry 1
    ventry 2
    ventry 3
    ventry 4
    .balign 0x80
    b irq_entry          // 5: IRQ из EL1
    ventry 6
    ventry 7
    .balign 0x80
    b sync_el0_entry     // 8: синхронное исключение из EL0 (svc, ошибки)
    .balign 0x80
    b irq_entry          // 9: IRQ из EL0
    ventry 10
    ventry 11
    ventry 12
    ventry 13
    ventry 14
    ventry 15

exc_common:
    ldr x1, =exc_stack_top
    mov sp, x1
    bl exc_handler
1:  wfe
    b 1b

irq_entry:
    save_frame
    mov x0, sp
    bl irq_handler
    mov sp, x0
    restore_frame
    eret

sync_el0_entry:
    save_frame
    mov x0, sp
    bl sync_el0_handler
    mov sp, x0
    restore_frame
    eret

.section .bss
.balign 16
exc_stack:
    .space 4096
exc_stack_top:
