#include "mm.h"
void kprintf(const char *fmt, ...);

#define PTE_BLOCK    (1UL)
#define PTE_TABLE    (3UL)
#define PTE_USER     (1UL << 6)        // AP[1]: доступно из EL0
#define PTE_RO       (1UL << 7)        // AP[2]: только чтение
#define PTE_AF       (1UL << 10)
#define PTE_SH_INNER (3UL << 8)
#define PTE_ATTR(n)  ((unsigned long)(n) << 2)
#define PTE_PXN      (1UL << 53)
#define PTE_UXN      (1UL << 54)
#define PA_MASK      0x0000fffffffff000UL

#define ATTR_DEVICE 0
#define ATTR_NORMAL 1

#define RAM_BASE 0x40000000UL
#define RAM_MB   128

extern char __text_start[], __text_end[], __rodata_end[], __user_end[];
extern char stack_area[];

static unsigned long l1[512] __attribute__((aligned(4096)));
static unsigned long l2[512] __attribute__((aligned(4096)));
static unsigned long l3[512] __attribute__((aligned(4096)));

void mmu_init(void) {
    unsigned long normal = PTE_AF | PTE_SH_INNER | PTE_ATTR(ATTR_NORMAL);

    l1[0] = PTE_BLOCK | PTE_AF | PTE_ATTR(ATTR_DEVICE) | PTE_PXN | PTE_UXN;
    l1[1] = (unsigned long)l2 | PTE_TABLE;
    l2[0] = (unsigned long)l3 | PTE_TABLE;
    for (unsigned i = 1; i < RAM_MB / 2; i++)
        l2[i] = (RAM_BASE + i * 0x200000UL) | PTE_BLOCK | normal | PTE_PXN | PTE_UXN;

    // Ядро полностью закрыто от EL0 (нет PTE_USER), исполнять в EL0 нельзя нигде (UXN)
    for (unsigned i = 0; i < 512; i++) {
        unsigned long pa = RAM_BASE + i * 4096UL;
        unsigned long f = PTE_TABLE | normal | PTE_UXN;
        if (pa < (unsigned long)__text_end)      f |= PTE_RO;                // код ядра: RX
        else if (pa < (unsigned long)__user_end) f |= PTE_RO | PTE_PXN;      // rodata и образ .user: R
        else                                     f |= PTE_PXN;               // данные: RW
        l3[i] = pa | f;
    }

    // guard pages под стеками ядерных задач
    for (unsigned i = 0; i < 8; i++)
        l3[((unsigned long)stack_area + i * 16384UL - RAM_BASE) / 4096] = 0;

    unsigned long mair = (0x00UL << 0) | (0xffUL << 8);
    unsigned long tcr  = 25UL | (1UL << 8) | (1UL << 10) | (3UL << 12)
                       | (0UL << 14) | (1UL << 23) | (2UL << 32);

    asm volatile(
        "msr mair_el1, %0\n"
        "msr tcr_el1, %1\n"
        "msr ttbr0_el1, %2\n"
        "dsb ish\n"
        "tlbi vmalle1\n"
        "ic iallu\n"
        "dsb ish\n"
        "isb\n"
        :: "r"(mair), "r"(tcr), "r"(l1) : "memory");

    unsigned long s;
    asm volatile("mrs %0, sctlr_el1" : "=r"(s));
    s |= (1UL << 0) | (1UL << 2) | (1UL << 12);
    asm volatile("msr sctlr_el1, %0\n isb" :: "r"(s) : "memory");
}

/* ---------- адресные пространства ---------- */
unsigned long *as_kernel(void) { return l1; }

unsigned long *as_new(void) {
    unsigned long *t = alloc_page();
    if (!t) return 0;
    t[0] = l1[0];                   // устройства
    t[1] = l1[1];                   // ядро и ОЗУ (общие таблицы)
    return t;
}

static unsigned long *next_table(unsigned long *t, unsigned idx) {
    if (!(t[idx] & 1)) {
        unsigned long *n = alloc_page();
        if (!n) return 0;
        t[idx] = (unsigned long)n | PTE_TABLE;
    }
    return (unsigned long *)(t[idx] & PA_MASK);
}

int as_map(unsigned long *as, unsigned long va, unsigned long pa, int rw) {
    if (va < USER_BASE || va >= (1UL << 39)) return -1;      // ядерную часть трогать нельзя
    unsigned long *t2 = next_table(as, (va >> 30) & 511);
    if (!t2) return -1;
    unsigned long *t3 = next_table(t2, (va >> 21) & 511);
    if (!t3) return -1;
    unsigned long f = PTE_TABLE | PTE_AF | PTE_SH_INNER | PTE_ATTR(ATTR_NORMAL) | PTE_USER | PTE_PXN;
    if (rw) f |= PTE_UXN;           // данные: RW, не исполняются
    else    f |= PTE_RO;            // код: RX
    t3[(va >> 12) & 511] = (pa & PA_MASK) | f;
    return 0;
}

void as_free(unsigned long *as) {
    for (unsigned i = 2; i < 512; i++) {                     // 0 и 1 общие
        if (!(as[i] & 1)) continue;
        unsigned long *t2 = (unsigned long *)(as[i] & PA_MASK);
        for (unsigned j = 0; j < 512; j++) {
            if (!(t2[j] & 1)) continue;
            unsigned long *t3 = (unsigned long *)(t2[j] & PA_MASK);
            for (unsigned k = 0; k < 512; k++)
                if (t3[k] & 1) free_page((void *)(t3[k] & PA_MASK));
            free_page(t3);
        }
        free_page(t2);
    }
    free_page(as);
}

void as_switch(unsigned long *as) {
    asm volatile(
        "dsb ish\n"
        "msr ttbr0_el1, %0\n"
        "isb\n"
        "tlbi vmalle1\n"
        "dsb ish\n"
        "isb\n" :: "r"(as) : "memory");
}

void sync_icache(void *p, unsigned long n) {
    unsigned long a = (unsigned long)p & ~63UL, e = (unsigned long)p + n;
    for (; a < e; a += 64) asm volatile("dc cvau, %0" :: "r"(a) : "memory");
    asm volatile("dsb ish\n ic ialluis\n dsb ish\n isb" ::: "memory");
}

void mmu_info(void) {
    unsigned long s, t, b, m;
    asm volatile("mrs %0, sctlr_el1" : "=r"(s));
    asm volatile("mrs %0, tcr_el1"   : "=r"(t));
    asm volatile("mrs %0, ttbr0_el1" : "=r"(b));
    asm volatile("mrs %0, mair_el1"  : "=r"(m));
    kprintf("SCTLR_EL1 = %016lx (M=%lu C=%lu I=%lu)\n", s, s & 1, (s >> 2) & 1, (s >> 12) & 1);
    kprintf("TCR_EL1   = %016lx\nTTBR0_EL1 = %016lx  (таблица текущей задачи)\nMAIR_EL1  = %016lx\n", t, b, m);
    kprintf("kernel text   %p - %p  RX (EL1)\n", __text_start, __text_end);
    kprintf("kernel rodata %p - %p  R\n", __text_end, __rodata_end);
    kprintf("user image    %p - %p  R (шаблон для копирования)\n", __rodata_end, __user_end);
    kprintf("user VA: code %p.., stack %p - %p, свои страницы у каждой задачи\n",
            (void *)USER_BASE, (void *)(USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE),
            (void *)USER_STACK_TOP);
}
