#include "blk.h"
void kprintf(const char *fmt, ...);
void *alloc_page(void);

#define VIRTIO_BASE   0x0a000000UL
#define VIRTIO_STRIDE 0x200UL
#define VIRTIO_SLOTS  32
#define VREG(b, off)  (*(volatile unsigned int *)((b) + (off)))

#define QSZ 8

struct vdesc { unsigned long addr; unsigned int len; unsigned short flags, next; };

/* Всё в одной странице: */
static unsigned char *page;
#define DESC   ((volatile struct vdesc *)(page + 0x000))     /* 8 * 16 байт */
#define AVAIL  ((volatile unsigned short *)(page + 0x080))   /* flags, idx, ring[8] */
#define USED   ((volatile unsigned short *)(page + 0x100))   /* flags, idx, затем записи */
#define REQ    ((volatile unsigned int *)(page + 0x200))     /* заголовок запроса, 16 байт */
#define STATUS ((volatile unsigned char *)(page + 0x210))
#define DATA   (page + 0x400)

static unsigned long base, capacity;
static unsigned short last_used;

int blk_ready(void) { return base != 0; }
unsigned long blk_capacity(void) { return capacity; }
int blk_status(void) { return *STATUS; }
const unsigned char *blk_data(void) { return DATA; }

static void set64(unsigned long b, unsigned lo_off, unsigned long v) {
    VREG(b, lo_off)     = (unsigned int)v;
    VREG(b, lo_off + 4) = (unsigned int)(v >> 32);
}

int blk_init(void) {
    unsigned long b = 0;
    int slot = -1;
    for (int i = 0; i < VIRTIO_SLOTS; i++) {
        unsigned long a = VIRTIO_BASE + i * VIRTIO_STRIDE;
        if (VREG(a, 0x000) == 0x74726976 && VREG(a, 0x008) == 2) { b = a; slot = i; break; }
    }
    if (!b) { kprintf("[blk] no virtio-blk device found\n"); return -1; }

    unsigned ver = VREG(b, 0x004);
    if (ver != 2) {
        kprintf("[blk] device is version %u, need 2 (add -global virtio-mmio.force-legacy=false)\n", ver);
        return -1;
    }

    VREG(b, 0x070) = 0;                       /* reset */
    VREG(b, 0x070) = 1;                       /* ACKNOWLEDGE */
    VREG(b, 0x070) = 1 | 2;                   /* DRIVER */
    VREG(b, 0x024) = 0; VREG(b, 0x020) = 0;   /* features 0..31: ничего не берём */
    VREG(b, 0x024) = 1; VREG(b, 0x020) = 1;   /* features 32..63: VIRTIO_F_VERSION_1 */
    VREG(b, 0x070) = 1 | 2 | 8;               /* FEATURES_OK */
    if (!(VREG(b, 0x070) & 8)) { kprintf("[blk] features rejected\n"); return -1; }

    VREG(b, 0x030) = 0;                       /* очередь 0 */
    if (VREG(b, 0x044) || VREG(b, 0x034) < QSZ) { kprintf("[blk] bad queue\n"); return -1; }

    page = alloc_page();
    if (!page) return -1;

    VREG(b, 0x038) = QSZ;
    set64(b, 0x080, (unsigned long)page + 0x000);   /* descriptor table */
    set64(b, 0x090, (unsigned long)page + 0x080);   /* available ring */
    set64(b, 0x0a0, (unsigned long)page + 0x100);   /* used ring */
    VREG(b, 0x044) = 1;                             /* QueueReady */
    VREG(b, 0x070) = 1 | 2 | 8 | 4;                 /* DRIVER_OK */

    capacity = (unsigned long)VREG(b, 0x100) | ((unsigned long)VREG(b, 0x104) << 32);
    base = b;
    kprintf("[blk] virtio-blk at slot %d, irq %d, %lu sectors (%lu KiB)\n",
            slot, 48 + slot, capacity, capacity / 2);
    return 48 + slot;
}


int blk_irq(void) {
    if (!base) return 0;
    unsigned st = VREG(base, 0x060);
    VREG(base, 0x064) = st;               /* InterruptACK */
    asm volatile("dsb sy" ::: "memory");
    if (USED[1] != last_used) { last_used = USED[1]; return 1; }
    return 0;
}
unsigned char *blk_buf(void) { return DATA; }
int blk_start(unsigned long sector, int write) {
    if (!base) return -1;
    REQ[0] = write ? 1 : 0;           /* VIRTIO_BLK_T_OUT = 1, T_IN = 0 */
    REQ[1] = 0;
    REQ[2] = (unsigned int)sector;
    REQ[3] = (unsigned int)(sector >> 32);
    *STATUS = 0xff;
    DESC[0].addr = (unsigned long)REQ;    DESC[0].len = 16;  DESC[0].flags = 1;     DESC[0].next = 1;
    /* при записи устройство только читает буфер (без флага WRITE) */
    DESC[1].addr = (unsigned long)DATA;   DESC[1].len = 512; DESC[1].flags = write ? 1 : (1 | 2); DESC[1].next = 2;
    DESC[2].addr = (unsigned long)STATUS; DESC[2].len = 1;   DESC[2].flags = 2;     DESC[2].next = 0;
    AVAIL[2 + (AVAIL[1] % QSZ)] = 0;
    asm volatile("dsb sy" ::: "memory");
    AVAIL[1] = (unsigned short)(AVAIL[1] + 1);
    asm volatile("dsb sy" ::: "memory");
    VREG(base, 0x050) = 0;
    return 0;
}
