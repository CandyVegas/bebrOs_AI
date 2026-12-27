/* ---------- Диск: один запрос за раз ---------- */
enum { D_IDLE = 0, D_PENDING, D_DONE };
static volatile int disk_state;
static volatile int disk_owner;
static volatile int disk_orphan;

static void wake_blocked(void) {
    for (int i = 1; i < MAX_TASKS; i++)
        if (tasks[i].state == T_BLOCKED) tasks[i].state = T_RUNNABLE;
}

static void disk_irq(void) {
    if (blk_irq() && disk_state == D_PENDING) { disk_state = disk_orphan ? D_IDLE : D_DONE; disk_orphan = 0; }
    wake_blocked();
}

/* Обслуживает SYS_DISKREAD и SYS_DISKWRITE (различает по x8 = fr[8]). */
static unsigned long sys_disk_read(unsigned long sp) {
    unsigned long *fr = (unsigned long *)sp;
    int write = (fr[8] == SYS_DISKWRITE);
    unsigned long sector = fr[0], buf = fr[1];
    unsigned long ss = USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE;
    if (!blk_ready() || sector >= blk_capacity() || buf < ss || buf > USER_STACK_TOP - 512) {
        fr[0] = (unsigned long)-1;
        return sp;
    }
    if (disk_state == D_IDLE) {
        if (write) {                                  // активна TTBR0 этой задачи
            volatile unsigned char *u = (volatile unsigned char *)buf;
            unsigned char *d = blk_buf();
            for (int i = 0; i < 512; i++) d[i] = u[i];
        }
        if (blk_start(sector, write) < 0) { fr[0] = (unsigned long)-1; return sp; }
        disk_state = D_PENDING;
        disk_owner = cur;
    }
    if (disk_owner == cur && disk_state == D_DONE) {
        if (!write) {
            const unsigned char *d = blk_data();
            volatile unsigned char *u = (volatile unsigned char *)buf;
            for (int i = 0; i < 512; i++) u[i] = d[i];
        }
        fr[0] = blk_status() == 0 ? 0 : (unsigned long)-1;
        disk_state = D_IDLE;
        wake_blocked();
        return sp;
    }
    fr[31] -= 4;                    // повторить svc после пробуждения
    tasks[cur].state = T_BLOCKED;
    return schedule(sp);
}
