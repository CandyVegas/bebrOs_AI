/* ---------- Загрузка программы: образ приходит из EL0 по секторам ---------- */
#define XMAX_PAGES 16                       /* до 64 КиБ */
/* состояние загрузчика у каждой задачи своё (индекс cur); имена прежние - макросы */
static unsigned char *x_pg_a[MAX_TASKS][XMAX_PAGES];
static unsigned x_npg_a[MAX_TASKS];
static unsigned long x_size_a[MAX_TASKS];          /* 0 = загрузки нет */
static char x_args_a[MAX_TASKS][256];
static unsigned x_alen_a[MAX_TASKS];
#define x_pg   (x_pg_a[cur])
#define x_npg  (x_npg_a[cur])
#define x_size (x_size_a[cur])
#define x_args (x_args_a[cur])
#define x_alen (x_alen_a[cur])
/* сброс загрузчика умершей задачи id */
static void x_drop(int id) {
    for (unsigned i = 0; i < x_npg_a[id]; i++) free_page(x_pg_a[id][i]);
    x_npg_a[id] = 0; x_size_a[id] = 0; x_alen_a[id] = 0;
}

static void x_discard(void) {
    for (unsigned i = 0; i < x_npg; i++) free_page(x_pg[i]);
    x_npg = 0; x_size = 0;
}


static long sys_exec(unsigned long *fr) {
    unsigned long ss = USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE;
    switch (fr[8]) {
    case SYS_XBEGIN: {
        unsigned long size = fr[0];
        x_discard();                                       /* незавершённая загрузка сбрасывается */
        if (size == 0 || size > XMAX_PAGES * PAGE_SIZE) return -1;
        unsigned n = (size + PAGE_SIZE - 1) / PAGE_SIZE;
        for (unsigned i = 0; i < n; i++) {
            unsigned char *p = alloc_page();
            if (!p) { x_discard(); return -1; }
            for (int k = 0; k < PAGE_SIZE; k++) p[k] = 0;
            x_pg[x_npg++] = p;
        }
        x_size = size;
        return 0;
    }
    case SYS_XPUT: {
        unsigned long off = fr[0], buf = fr[1];
        if (!x_size || off >= x_size || (off & 511) || buf < ss || buf > USER_STACK_TOP - 512) return -1;
        volatile unsigned char *u = (volatile unsigned char *)buf;   /* TTBR0 вызывающей задачи */
        unsigned char *d = x_pg[off / PAGE_SIZE] + off % PAGE_SIZE;
        for (int i = 0; i < 512; i++) d[i] = u[i];
        return 0;
    }
    default:   /* SYS_XGO */
        if (!x_size) return -1;
        return -1;
    }
}

/* ---------- Ожидание завершения ---------- */



/* ---------- kill и Ctrl+C ---------- */
static int kill_task(int id) {
    if (id < 1 || id >= MAX_TASKS) return -1;
    int s = tasks[id].state;
    if (s == T_FREE || s == T_DEAD || s == T_ZOMBIE) return -1;
    if (disk_owner == id && disk_state != D_IDLE) {      /* не оставляем диск без владельца */
        if (disk_state == D_PENDING) disk_orphan = 1; else disk_state = D_IDLE;
        wake_blocked();
    }
    fd_closeall(id);
    tasks[id].state = T_DEAD;
    kprintf("[kernel] task %d killed by user\n", id);
    task_gone(id, 256);
    return 0;
}


/* ---------- Аргументы программы ---------- */

static long sys_xargs(unsigned long *fr) {
    unsigned long ss = USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE;
    unsigned long buf = fr[0], len = fr[1];
    if (len > 255 || buf < ss || buf > USER_STACK_TOP - len) return -1;
    volatile const char *u = (volatile const char *)buf;        /* TTBR0 вызывающей задачи */
    for (unsigned long i = 0; i < len; i++) x_args[i] = u[i];
    x_args[len] = 0;
    x_alen = (unsigned)len;
    return 0;
}

/* Собирает AS из загруженного образа x_pg и аргументов x_args текущей задачи.
   Страницы образа забирает в любом случае (при ошибке освобождает). 0 = ошибка. */
static unsigned long *x_build(unsigned long *argc_out, unsigned long *argv_out) {
    unsigned alen = x_alen, n = x_npg, mapped = 0;
    x_alen = 0;
    unsigned long *as = as_new();
    if (as) {
        for (; mapped < n; mapped++) {
            sync_icache(x_pg[mapped], PAGE_SIZE);
            if (as_map(as, USER_BASE + mapped * PAGE_SIZE, (unsigned long)x_pg[mapped], 0) < 0) break;
        }
        if (mapped < n) { as_free(as); as = 0; }        /* освободит уже отображённые */
    }
    if (!as) {
        for (unsigned j = mapped; j < n; j++) free_page(x_pg[j]);
        x_npg = 0; x_size = 0;
        return 0;
    }
    x_npg = 0; x_size = 0;
    unsigned char *top = 0;
    for (int i = 0; i < USER_STACK_PAGES; i++) {
        unsigned char *pg = alloc_page();
        if (!pg) { as_free(as); return 0; }
        for (int k = 0; k < PAGE_SIZE; k++) pg[k] = 0;
        if (as_map(as, USER_STACK_TOP - (i + 1) * PAGE_SIZE, (unsigned long)pg, 1) < 0) {
            free_page(pg); as_free(as); return 0;
        }
        if (i == 0) top = pg;                           /* верхняя страница стека */
    }
    unsigned long va0 = USER_STACK_TOP - PAGE_SIZE;
    unsigned off = PAGE_SIZE - ((alen + 8) & ~7u);
    unsigned char *s = top + off;
    for (unsigned k = 0; k < alen; k++) s[k] = (unsigned char)x_args[k];
    unsigned long ptrs[16];
    unsigned argc = 0;
    for (unsigned k = 0; k < alen; ) {
        if (s[k] == ' ') { s[k++] = 0; continue; }
        if (argc < 15) ptrs[argc++] = va0 + off + k;
        while (k < alen && s[k] != ' ') k++;
    }
    unsigned aoff = (off - (argc + 1) * 8) & ~15u;
    unsigned long *argv = (unsigned long *)(top + aoff);
    for (unsigned k = 0; k < argc; k++) argv[k] = ptrs[k];
    argv[argc] = 0;
    *argc_out = argc;
    *argv_out = va0 + aoff;
    return as;
}
/* SYS_XEXEC: текущая задача заменяет свой образ загруженным (XBEGIN/XPUT/XARGS) */
static unsigned long sys_xexec(unsigned long sp) {
    unsigned long *fr = (unsigned long *)sp;
    if (!x_size) { fr[0] = (unsigned long)-1; return sp; }
    unsigned n = x_npg;
    unsigned long argc, argv;
    unsigned long *as = x_build(&argc, &argv);
    if (!as) { fr[0] = (unsigned long)-1; return sp; }  /* старый образ цел */
    unsigned long *old = tasks[cur].as;
    tasks[cur].as = as;
    as_switch(as);
    as_free(old);
    task_img[cur] = n * PAGE_SIZE;
    for (int i = 0; i < FRAME_SIZE / 8; i++) fr[i] = 0;
    fr[0]  = argc;
    fr[1]  = argv;
    fr[31] = USER_BASE;
    fr[32] = 0;
    fr[33] = argv;
    return sp;
}
