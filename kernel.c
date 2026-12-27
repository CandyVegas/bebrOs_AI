#include <stdarg.h>
#include "mm.h"
#include "blk.h"

void mmu_init(void);
void mmu_info(void);

#define REG32(a) (*(volatile unsigned int *)(a))

/* ---------- UART (PL011) ---------- */
#define UART_BASE 0x09000000UL
#define UARTDR   REG32(UART_BASE + 0x00)
#define UARTFR   REG32(UART_BASE + 0x18)
#define UARTIMSC REG32(UART_BASE + 0x38)
#define UARTICR  REG32(UART_BASE + 0x44)

static void uart_raw(char c) {
    while (UARTFR & (1 << 5));
    UARTDR = c;
}

static void uart_putc(char c) {
    if (c == '\n') uart_raw('\r');
    uart_raw(c);
}

static void uart_puts(const char *s) {
    while (*s) uart_putc(*s++);
}

#define RX_SIZE 4096
static char rx_buf[RX_SIZE];
static volatile unsigned rx_head, rx_tail;

static void ctrl_c(void);
static void uart_rx_irq(void) {
    UARTICR = 0x7ff;            /* сначала сброс, потом чтение: байт, пришедший позже, снова поднимет прерывание */
    while (!(UARTFR & (1 << 4))) {
        char c = UARTDR & 0xff;
        if (c == 3) { ctrl_c(); continue; }
        unsigned nh = (rx_head + 1) % RX_SIZE;
        if (nh != rx_tail) { rx_buf[rx_head] = c; rx_head = nh; }
    }
}

static int rx_pop(void) {
    if (rx_head == rx_tail) return -1;
    char c = rx_buf[rx_tail];
    rx_tail = (rx_tail + 1) % RX_SIZE;
    return (unsigned char)c;
}

/* ---------- kprintf ---------- */
static void put_num(unsigned long v, unsigned base, int width, char pad) {
    char tmp[24];
    int i = 0;
    do { tmp[i++] = "0123456789abcdef"[v % base]; v /= base; } while (v);
    for (int w = i; w < width; w++) uart_putc(pad);
    while (i--) uart_putc(tmp[i]);
}

void kprintf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    for (; *fmt; fmt++) {
        if (*fmt != '%') { uart_putc(*fmt); continue; }
        fmt++;
        char pad = ' ';
        int width = 0, lng = 0;
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        while (*fmt == 'l') { lng = 1; fmt++; }
        switch (*fmt) {
        case 'd': {
            long v = lng ? va_arg(ap, long) : va_arg(ap, int);
            unsigned long u = v;
            if (v < 0) { uart_putc('-'); u = -u; }
            put_num(u, 10, width, pad);
            break;
        }
        case 'u':
            put_num(lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int), 10, width, pad);
            break;
        case 'x':
            put_num(lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int), 16, width, pad);
            break;
        case 'p':
            uart_puts("0x");
            put_num((unsigned long)va_arg(ap, void *), 16, 16, '0');
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            uart_puts(s ? s : "(null)");
            break;
        }
        case 'c': uart_putc((char)va_arg(ap, int)); break;
        case '%': uart_putc('%'); break;
        case 0:   va_end(ap); return;
        default:  uart_putc('%'); uart_putc(*fmt); break;
        }
    }
    va_end(ap);
}

/* ---------- Управление прерываниями ---------- */
static inline unsigned long irq_save(void) {
    unsigned long f;
    asm volatile("mrs %0, daif\n msr daifset, #2" : "=r"(f) :: "memory");
    return f;
}

static inline void irq_restore(unsigned long f) {
    asm volatile("msr daif, %0" :: "r"(f) : "memory");
}

/* ---------- Исключения ---------- */
static const char *ec_name(unsigned long ec) {
    switch (ec) {
    case 0x00: return "Unknown reason / undefined instruction";
    case 0x01: return "WFI/WFE trapped";
    case 0x07: return "FP/SIMD access trapped";
    case 0x0e: return "Illegal execution state";
    case 0x18: return "System register access trapped";
    case 0x15: return "SVC from AArch64";
    case 0x20: case 0x21: return "Instruction abort";
    case 0x22: return "PC alignment fault";
    case 0x24: case 0x25: return "Data abort";
    case 0x26: return "SP alignment fault";
    case 0x3c: return "BRK instruction";
    default:   return "Other";
    }
}

void exc_handler(unsigned long idx) {
    unsigned long esr, elr, far;
    asm volatile("mrs %0, esr_el1" : "=r"(esr));
    asm volatile("mrs %0, elr_el1" : "=r"(elr));
    asm volatile("mrs %0, far_el1" : "=r"(far));

    kprintf("\n*** EXCEPTION ***\n");
    kprintf("vector: %lu\n", idx);
    kprintf("ESR_EL1: %016lx\n", esr);
    kprintf("  EC: 0x%x (%s)\n", (unsigned)(esr >> 26), ec_name(esr >> 26));
    kprintf("ELR_EL1: %016lx\n", elr);
    kprintf("FAR_EL1: %016lx\n", far);
    kprintf("System halted.\n");
}

/* ---------- Физический аллокатор страниц ---------- */
#define RAM_START 0x40000000UL
#define RAM_SIZE  (128UL * 1024 * 1024)
#define RAM_END   (RAM_START + RAM_SIZE)

extern char stack_top[];

struct fpage { struct fpage *next; };
static struct fpage *free_list;
static unsigned long free_pages, total_pages;

void free_page(void *p) {
    unsigned long f = irq_save();
    struct fpage *fp = p;
    fp->next = free_list;
    free_list = fp;
    free_pages++;
    irq_restore(f);
}

void *alloc_page(void) {
    unsigned long f = irq_save();
    struct fpage *p = free_list;
    if (p) { free_list = p->next; free_pages--; }
    irq_restore(f);
    if (p) {
        unsigned long *q = (unsigned long *)p;
        for (unsigned i = 0; i < PAGE_SIZE / 8; i++) q[i] = 0;
    }
    return p;
}

static void pmm_init(void) {
    unsigned long start = ((unsigned long)stack_top + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    for (unsigned long p = RAM_END - PAGE_SIZE; p >= start; p -= PAGE_SIZE) {
        free_page((void *)p);
        total_pages++;
    }
}

/* ---------- GICv2 ---------- */
#define GICD_BASE 0x08000000UL
#define GICC_BASE 0x08010000UL
#define GICD_CTLR          REG32(GICD_BASE + 0x000)
#define GICD_ISENABLER(n)  REG32(GICD_BASE + 0x100 + 4 * (n))
#define GICD_IPRIORITYR(n) (*(volatile unsigned char *)(GICD_BASE + 0x400 + (n)))
#define GICD_ITARGETSR(n)  (*(volatile unsigned char *)(GICD_BASE + 0x800 + (n)))
#define GICC_CTLR          REG32(GICC_BASE + 0x000)
#define GICC_PMR           REG32(GICC_BASE + 0x004)
#define GICC_IAR           REG32(GICC_BASE + 0x00c)
#define GICC_EOIR          REG32(GICC_BASE + 0x010)

#define IRQ_VTIMER 27
#define IRQ_UART   33

static void gic_init(void) {
    GICD_CTLR = 0;
    GICC_PMR  = 0xff;
    GICC_CTLR = 1;
    GICD_CTLR = 1;
}

static void gic_enable_irq(unsigned id) {
    GICD_IPRIORITYR(id) = 0x80;
    if (id >= 32) GICD_ITARGETSR(id) = 1;
    GICD_ISENABLER(id / 32) = 1u << (id % 32);
}

/* ---------- Generic timer ---------- */
#define TICK_HZ 100

static unsigned long timer_freq;
static volatile unsigned long ticks;

static void timer_reload(void) {
    asm volatile("msr cntv_tval_el0, %0" :: "r"(timer_freq / TICK_HZ));
}

static void timer_init(void) {
    asm volatile("mrs %0, cntfrq_el0" : "=r"(timer_freq));
    if (!timer_freq) timer_freq = 62500000;
    timer_reload();
    asm volatile("msr cntv_ctl_el0, %0" :: "r"(1UL));
    asm volatile("isb");
}

/* ---------- Задачи и планировщик ---------- */
#define MAX_TASKS  8
#define STACK_SLOT (4 * 4096UL)
#define FRAME_SIZE 272

char stack_area[MAX_TASKS * STACK_SLOT] __attribute__((aligned(4096)));   // ядерные стеки

enum { T_FREE = 0, T_RUNNABLE, T_SLEEPING, T_BLOCKED, T_DEAD, T_WAITING, T_ZOMBIE };
static void task_gone(int id, unsigned long code);
static int parent[MAX_TASKS];
static unsigned char in_wait[MAX_TASKS];
static unsigned char fgchild[MAX_TASKS];
static unsigned long exit_code[MAX_TASKS];

struct task {
    unsigned long sp;               // сохранённый кадр (на ядерном стеке)
    unsigned long wake;
    unsigned long *as;              // таблица страниц (TTBR0)
    volatile int state;
};

static struct task tasks[MAX_TASKS];    // задача 0 = idle
static volatile int cur;
static unsigned long idle_ticks;

static unsigned long schedule(unsigned long sp) {
    int prev = cur;
    tasks[prev].sp = sp;

    for (int i = 1; i < MAX_TASKS; i++)
        if (tasks[i].state == T_SLEEPING && (long)(ticks - tasks[i].wake) >= 0)
            tasks[i].state = T_RUNNABLE;

    int next = 0;
    const int n = MAX_TASKS - 1;
    for (int i = 1; i <= n; i++) {
        int c = ((prev + i - 1) % n) + 1;
        if (tasks[c].state == T_RUNNABLE) { next = c; break; }
    }
    cur = next;

    if (tasks[next].as != tasks[prev].as)
        as_switch(tasks[next].as);

    // Мёртвые задачи: освобождаем пространство, когда оно точно не активно
    for (int i = 1; i < MAX_TASKS; i++)
        if (tasks[i].state == T_DEAD && i != prev && i != next) {
            as_free(tasks[i].as);
            tasks[i].as = 0;
            tasks[i].state = parent[i] ? T_ZOMBIE : T_FREE;
        }

    return tasks[next].sp;
}

static unsigned disk_irq_id = 0xffff;
static void disk_irq(void);
unsigned long irq_handler(unsigned long sp) {
    unsigned iar = GICC_IAR;
    unsigned id = iar & 0x3ff;

    if (id == IRQ_UART) {
        uart_rx_irq();
        for (int i = 1; i < MAX_TASKS; i++)
            if (tasks[i].state == T_BLOCKED) tasks[i].state = T_RUNNABLE;
        sp = schedule(sp);
    } else if (id == disk_irq_id) {
        disk_irq();
        sp = schedule(sp);
    } else if (id == IRQ_VTIMER) {
        ticks++;
        timer_reload();
        sp = schedule(sp);
        if (cur == 0) idle_ticks++;
    }
    if (id < 1020)
        GICC_EOIR = iar;
    return sp;
}

/* ---------- Пользовательские задачи и системные вызовы ---------- */
extern char __user_start[], __user_end[];
extern void user_shell(long);

#define UCODE_SIZE ((unsigned long)(__user_end - __user_start))
static unsigned long task_img[MAX_TASKS];
#define CUR_CODE_SIZE (task_img[cur] ? task_img[cur] : UCODE_SIZE)
#define NFD 8
enum { FD_NONE = 0, FD_CON };
static unsigned char fdt[MAX_TASKS][NFD];
static void fd_inherit(int id);
static void fd_closeall(int id);
static void fd_init(int id) {
    for (int i = 0; i < NFD; i++) fdt[id][i] = i < 3 ? FD_CON : FD_NONE;
}

enum { SYS_WRITE = 1, SYS_EXIT, SYS_TICKS, SYS_SLEEP, SYS_YIELD, SYS_GETC, SYS_SPAWN, SYS_INFO, SYS_DISKREAD, SYS_DISKWRITE, SYS_XBEGIN, SYS_XPUT, SYS_XGO, SYS_KILL, SYS_XARGS, SYS_READ, SYS_FDWRITE, SYS_CLOSE, SYS_DUP, SYS_PIPE, SYS_DUP2, SYS_XFD, SYS_ISATTY, SYS_OPEN, SYS_FORK, SYS_WAIT, SYS_XEXEC };

/* Строит адресное пространство: копия образа .user + стек с guard page */
static unsigned long *build_as(void) {
    unsigned long *as = as_new();
    if (!as) return 0;

    for (unsigned long off = 0; off < UCODE_SIZE; off += PAGE_SIZE) {
        unsigned long *pg = alloc_page();
        if (!pg) { as_free(as); return 0; }
        const unsigned long *src = (const unsigned long *)(__user_start + off);
        for (unsigned i = 0; i < PAGE_SIZE / 8; i++) pg[i] = src[i];
        sync_icache(pg, PAGE_SIZE);
        if (as_map(as, USER_BASE + off, (unsigned long)pg, 0) < 0) {
            free_page(pg); as_free(as); return 0;
        }
    }
    for (int i = 0; i < USER_STACK_PAGES; i++) {
        void *pg = alloc_page();
        if (!pg) { as_free(as); return 0; }
        if (as_map(as, USER_STACK_TOP - (i + 1) * PAGE_SIZE, (unsigned long)pg, 1) < 0) {
            free_page(pg); as_free(as); return 0;
        }
    }
    return as;
}

static int spawn_user(void (*entry)(long), long arg) {
    unsigned long f = irq_save();
    int id = -1;
    for (int i = 1; i < MAX_TASKS; i++)
        if (tasks[i].state == T_FREE) { id = i; break; }
    if (id < 0) { irq_restore(f); return -1; }

    unsigned long *as = build_as();
    if (!as) { irq_restore(f); return -1; }

    unsigned long base = (unsigned long)stack_area + id * STACK_SLOT;
    unsigned long *fr = (unsigned long *)(base + STACK_SLOT - FRAME_SIZE);
    for (int i = 0; i < FRAME_SIZE / 8; i++) fr[i] = 0;
    fr[0]  = (unsigned long)arg;
    fr[31] = USER_BASE + ((unsigned long)entry - (unsigned long)__user_start);   // ELR (пользовательский VA)
    fr[32] = 0;                                                                  // EL0t, IRQ разрешены
    fr[33] = USER_STACK_TOP;                                                     // SP_EL0

    tasks[id].sp    = (unsigned long)fr;
    tasks[id].wake  = 0;
    tasks[id].as    = as;
    task_img[id] = 0;
    fd_init(id);
    tasks[id].state = T_RUNNABLE;
    irq_restore(f);
    return id;
}

static int user_range_ok(unsigned long p, unsigned long n) {
    unsigned long cs = USER_BASE, ce = USER_BASE + CUR_CODE_SIZE;
    unsigned long se = USER_STACK_TOP, ss = se - USER_STACK_PAGES * PAGE_SIZE;
    if (n > 256 || p + n < p) return 0;
    return (p >= cs && p + n <= ce) || (p >= ss && p + n <= se);
}

static long sys_write(unsigned long p, unsigned long n) {
    if (n > 256) n = 256;
    if (!user_range_ok(p, n)) return -1;
    for (unsigned long i = 0; i < n; i++) uart_putc(((const char *)p)[i]);
    return (long)n;
}

static void ps_dump(void) {
    static const char *st[] = { "free", "run", "sleep", "block", "dead", "wait", "zomb" };
    kprintf("idle %lu of %lu ticks\n", idle_ticks, ticks);
    for (int i = 0; i < MAX_TASKS; i++)
        if (tasks[i].state != T_FREE)
            kprintf("%d: %s ttbr0=%p%s%s\n", i, st[tasks[i].state], (void *)tasks[i].as,
                    i == 0 ? " (idle)" : "", i == cur ? " <- current" : "");
}

static void sys_info(long what) {
    if (what == 0)
        kprintf("free %lu / %lu pages (%lu KiB free)\n",
                free_pages, total_pages, free_pages * PAGE_SIZE / 1024);
    else if (what == 1) ps_dump();
    else if (what == 2) mmu_info();
}

#include "fd.inc"
#include "disk.inc"
#include "fsk.inc"
#include "exec.inc"
#include "proc.inc"
unsigned long sync_el0_handler(unsigned long sp) {
    unsigned long *fr = (unsigned long *)sp;
    unsigned long esr;
    asm volatile("mrs %0, esr_el1" : "=r"(esr));

    if ((esr >> 26) == 0x15) {
        switch (fr[8]) {
        case SYS_WRITE:
            return fd_write_sc(sp, 1, fr[0], fr[1]);
            return sp;
        case SYS_FORK: return sys_fork(sp);
        case SYS_WAIT: return sys_wait(sp);
        case SYS_XEXEC: return sys_xexec(sp);
        case SYS_OPEN: fr[0] = (unsigned long)fsk_open(fr[0], fr[1]); return sp;
        case SYS_READ:
            return fd_read(sp);
        case SYS_FDWRITE:
            return fd_write_sc(sp, (long)fr[0], fr[1], fr[2]);
            return sp;
        case SYS_CLOSE:
            { long cr = (long)fr[0]; int cres = 0; if (cr >= 0 && cr < NFD && fdt[cur][cr] != FD_NONE && !fsk_closing(fdt[cur][cr], &cres)) return fd_block(sp); long rr = fd_close(cr); fr[0] = (unsigned long)(rr < 0 ? rr : cres); }
            return sp;
        case SYS_DUP:
            fr[0] = (unsigned long)fd_dup((long)fr[0]);
            return sp;
        case SYS_PIPE:
            fr[0] = (unsigned long)fd_pipe(fr[0]);
            return sp;
        case SYS_DUP2:
            fr[0] = (unsigned long)fd_dup2((long)fr[0], (long)fr[1]);
            return sp;
        case SYS_TICKS:
            fr[0] = ticks;
            return sp;
        case SYS_YIELD:
            fr[0] = 0;
            return schedule(sp);
        case SYS_SLEEP: {
            unsigned long n = fr[0] > 100000 ? 100000 : fr[0];
            tasks[cur].wake  = ticks + n;
            tasks[cur].state = T_SLEEPING;
            fr[0] = 0;
            return schedule(sp);
        }
        case SYS_GETC: {
            int c = rx_pop();
            if (c >= 0) { fr[0] = (unsigned long)c; return sp; }
            fr[31] -= 4;
            tasks[cur].state = T_BLOCKED;
            return schedule(sp);
        }
        case SYS_DISKREAD: case SYS_DISKWRITE:
            return sys_disk_read(sp);
        case SYS_KILL:
            fr[0] = ((int)fr[0] == cur) ? (unsigned long)-1 : (unsigned long)(long)kill_task((int)fr[0]);
            return sp;
        case SYS_ISATTY: fr[0] = (fr[0] < NFD && fdt[cur][fr[0]] == FD_CON); return sp;
        case SYS_XARGS:
            fr[0] = (unsigned long)sys_xargs(fr);
            return sp;
        case SYS_XBEGIN: case SYS_XPUT:
            fr[0] = (unsigned long)sys_exec(fr); return sp;
            return sp;
        case SYS_INFO:
            sys_info((long)fr[0]);
            fr[0] = 0;
            return sp;
        case SYS_EXIT:
            if (!parent[cur]) kprintf("[kernel] task %d exited (code %ld)\n", cur, (long)fr[0]);
            task_gone(cur, fr[0] % 256);
            break;
        default:
            fr[0] = (unsigned long)-1;
            return sp;
        }
    } else {
        unsigned long far;
        asm volatile("mrs %0, far_el1" : "=r"(far));
        kprintf("\n[kernel] task %d killed: %s\n  ESR=%016lx ELR=%016lx FAR=%016lx\n",
                cur, ec_name(esr >> 26), esr, fr[31], far);
        task_gone(cur, 256);
    }
    fd_closeall(cur);
    tasks[cur].state = T_DEAD;
    return schedule(sp);
}

/* ---------- main: idle-задача ---------- */
void kmain(void) {
    pmm_init();
    mmu_init();
    tasks[0].state = T_RUNNABLE;
    tasks[0].as = as_kernel();
    cur = 0;

    gic_init();
    timer_init();
    gic_enable_irq(IRQ_VTIMER);
    gic_enable_irq(IRQ_UART);
    UARTIMSC = (1 << 4) | (1 << 6);
    { int bi = blk_init(); if (bi > 0) { disk_irq_id = bi; gic_enable_irq(bi); } }

    kprintf("MyOS v0.9: virtio-blk\n");
    int shell_id = spawn_user(user_shell, 0);

    asm volatile("msr daifclr, #2");

    for (;;) {
        if (shell_id < 0 || tasks[shell_id].state == T_FREE) {
            kprintf("[kernel] (re)starting shell\n");
            shell_id = spawn_user(user_shell, 0);
        }
        asm volatile("wfi");
    }
}
