/* дескрипторы, слой 2: консоль и каналы.
   код в fdt: 0 пусто, 1 консоль, 2+2p = чтение канала p, 3+2p = запись */
static void wake_blocked(void);
#define FD_PIPE0 2
#define PIPE_SZ  512
#define NPIPE    8
#define FD_BLOCK (-1000)
#define FD_FILE0 (FD_PIPE0 + 2 * NPIPE)
#define NFILE    8
static void fsk_ref(int i);
static void fsk_unref(int i);
static unsigned long fsk_read(unsigned long sp, int i, unsigned long p, unsigned long n);
static long fsk_write(int i, unsigned long p, unsigned long n);
static long fsk_write(int i, unsigned long p, unsigned long n);
struct pipe { unsigned char buf[PIPE_SZ]; unsigned head, tail, used; int rd, wr; };
static struct pipe pipes[NPIPE];
#define PIPE_OF(t)  (&pipes[((t) - FD_PIPE0) / 2])
#define IS_WEND(t)  ((((t) - FD_PIPE0) & 1) != 0)

static void fd_ref(int t) {
    if (t >= FD_FILE0) { fsk_ref(t - FD_FILE0); return; }
    if (t < FD_PIPE0) return;
    if (IS_WEND(t)) PIPE_OF(t)->wr++; else PIPE_OF(t)->rd++;
}
static void fd_unref(int t) {
    if (t >= FD_FILE0) { fsk_unref(t - FD_FILE0); return; }
    if (t < FD_PIPE0) return;
    struct pipe *p = PIPE_OF(t);
    if (IS_WEND(t)) p->wr--; else p->rd--;
    if (p->rd == 0 && p->wr == 0) p->head = p->tail = p->used = 0;
    wake_blocked();
}
static void fd_inherit(int id) {
    for (int i = 0; i < NFD; i++) { fdt[id][i] = i < 3 ? fdt[cur][i] : FD_NONE; fd_ref(fdt[id][i]); }
}
static void fd_closeall(int id) {
    for (int i = 0; i < NFD; i++) {
        int t = fdt[id][i];
        fdt[id][i] = FD_NONE;
        fd_unref(t);
    }
}
static unsigned long fd_block(unsigned long sp) {
    unsigned long *fr = (unsigned long *)sp;
    fr[31] -= 4;                         /* повторить svc после пробуждения */
    tasks[cur].state = T_BLOCKED;
    return schedule(sp);
}
static long fd_write(long fd, unsigned long p, unsigned long n) {
    if (fd < 0 || fd >= NFD) return -1;
    int t = fdt[cur][fd];
    if (t == FD_CON) return sys_write(p, n);
    if (t >= FD_FILE0) return fsk_write(t - FD_FILE0, p, n);
    if (t < FD_PIPE0 || !IS_WEND(t)) return -1;
    struct pipe *pp = PIPE_OF(t);
    if (pp->rd == 0) return -1;
    if (n == 0) return 0;
    if (n > 256) n = 256;
    if (!user_range_ok(p, n)) return -1;
    if (PIPE_SZ - pp->used < n) return FD_BLOCK;
    const volatile unsigned char *u = (const volatile unsigned char *)p;
    for (unsigned long i = 0; i < n; i++) {
        pp->buf[pp->head] = u[i];
        pp->head = (pp->head + 1) % PIPE_SZ;
    }
    pp->used += n;
    wake_blocked();
    return (long)n;
}
static unsigned long fd_write_sc(unsigned long sp, long fd, unsigned long p, unsigned long n) {
    unsigned long *fr = (unsigned long *)sp;
    long r = fd_write(fd, p, n);
    if (r == FD_BLOCK) return fd_block(sp);
    fr[0] = (unsigned long)r;
    return sp;
}
static long fd_close(long fd) {
    if (fd < 0 || fd >= NFD || fdt[cur][fd] == FD_NONE) return -1;
    int t = fdt[cur][fd];
    fdt[cur][fd] = FD_NONE;
    fd_unref(t);
    return 0;
}
static long fd_dup(long fd) {
    if (fd < 0 || fd >= NFD || fdt[cur][fd] == FD_NONE) return -1;
    for (int i = 0; i < NFD; i++)
        if (fdt[cur][i] == FD_NONE) {
            fdt[cur][i] = fdt[cur][fd];
            fd_ref(fdt[cur][i]);
            return i;
        }
    return -1;
}
static long fd_dup2(long old, long nw) {
    if (old < 0 || old >= NFD || nw < 0 || nw >= NFD || fdt[cur][old] == FD_NONE) return -1;
    if (old == nw) return nw;
    int t = fdt[cur][old];
    int prev = fdt[cur][nw];
    fdt[cur][nw] = t;
    fd_ref(t);
    fd_unref(prev);
    return nw;
}
static long fd_pipe(unsigned long p) {
    unsigned long ss = USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE;
    if (p < ss || p > USER_STACK_TOP - 8 || (p & 3)) return -1;
    int pi = -1, a = -1, b = -1;
    for (int i = 0; i < NPIPE; i++)
        if (pipes[i].rd == 0 && pipes[i].wr == 0) { pi = i; break; }
    for (int i = 0; i < NFD; i++)
        if (fdt[cur][i] == FD_NONE) { if (a < 0) a = i; else { b = i; break; } }
    if (pi < 0 || a < 0 || b < 0) return -1;
    pipes[pi].head = pipes[pi].tail = pipes[pi].used = 0;
    pipes[pi].rd = 1; pipes[pi].wr = 1;
    fdt[cur][a] = FD_PIPE0 + 2 * pi;
    fdt[cur][b] = FD_PIPE0 + 2 * pi + 1;
    volatile int *u = (volatile int *)p;
    u[0] = a; u[1] = b;
    return 0;
}
/* read: консоль блокируется до первого байта; канал блокируется, пока пуст и есть писатели */
static unsigned long fd_read(unsigned long sp) {
    unsigned long *fr = (unsigned long *)sp;
    unsigned long fd = fr[0], p = fr[1], n = fr[2];
    unsigned long ss = USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE;
    if (fd >= NFD || fdt[cur][fd] == FD_NONE) { fr[0] = (unsigned long)-1; return sp; }
    int t = fdt[cur][fd];
    if (t >= FD_FILE0) { if (n > 256) n = 256; if (p < ss || p + n < p || p + n > USER_STACK_TOP) { fr[0] = (unsigned long)-1; return sp; } return fsk_read(sp, t - FD_FILE0, p, n); }
    if (t >= FD_PIPE0 && IS_WEND(t)) { fr[0] = (unsigned long)-1; return sp; }
    if (n == 0) { fr[0] = 0; return sp; }
    if (n > 256) n = 256;
    if (p < ss || p + n < p || p + n > USER_STACK_TOP) { fr[0] = (unsigned long)-1; return sp; }
    volatile char *u = (volatile char *)p;
    unsigned long i = 0;
    if (t == FD_CON) {
        int c = rx_pop();
        if (c < 0) return fd_block(sp);
        u[i++] = (char)c;
        while (i < n && (c = rx_pop()) >= 0) u[i++] = (char)c;
        fr[0] = i;
        return sp;
    }
    struct pipe *pp = PIPE_OF(t);
    if (pp->used == 0) {
        if (pp->wr == 0) { fr[0] = 0; return sp; }      /* конец данных */
        return fd_block(sp);
    }
    while (i < n && pp->used) {
        u[i++] = (char)pp->buf[pp->tail];
        pp->tail = (pp->tail + 1) % PIPE_SZ;
        pp->used--;
    }
    fr[0] = i;
    wake_blocked();
    return sp;
}
