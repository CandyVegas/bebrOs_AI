/* proc.inc: fork / wait / зомби. Подключается после exec.inc. */

/* Вызывается из SYS_EXIT, исключения и kill_task при любой смерти задачи id. */
static void task_gone(int id, unsigned long code) {
    exit_code[id] = code;
    in_wait[id] = 0;
    x_drop(id);
    for (int i = 1; i < MAX_TASKS; i++) {          /* потомки умершего */
        if (parent[i] != id) continue;
        if (tasks[i].state == T_ZOMBIE) tasks[i].state = T_FREE;   /* AS уже освобождено */
        parent[i] = 0;                             /* живые становятся «отсоединёнными» */
    }
    int p = parent[id];
    if (p && tasks[p].state == T_BLOCKED) tasks[p].state = T_RUNNABLE;   /* разбудить wait */
}

static void fd_fork(int id) {
    for (int i = 0; i < NFD; i++) { fdt[id][i] = fdt[cur][i]; fd_ref(fdt[id][i]); }
}

static int clone_page(unsigned long *as, unsigned long va, int rw) {
    unsigned long *pg = alloc_page();
    if (!pg) return -1;
    const unsigned long *src = (const unsigned long *)va;
    for (unsigned i = 0; i < PAGE_SIZE / 8; i++) pg[i] = src[i];
    if (!rw) sync_icache(pg, PAGE_SIZE);
    if (as_map(as, va, (unsigned long)pg, rw) < 0) { free_page(pg); return -1; }
    return 0;
}

/* Копия пользовательской части текущего AS: образ (RX) + стек (RW). */
static unsigned long *clone_as(void) {
    unsigned long *as = as_new();
    if (!as) return 0;
    for (unsigned long off = 0; off < CUR_CODE_SIZE; off += PAGE_SIZE)
        if (clone_page(as, USER_BASE + off, 0) < 0) { as_free(as); return 0; }
    for (int i = 0; i < USER_STACK_PAGES; i++)
        if (clone_page(as, USER_STACK_TOP - (i + 1) * PAGE_SIZE, 1) < 0) { as_free(as); return 0; }
    return as;
}

static unsigned long sys_fork(unsigned long sp) {
    unsigned long *fr = (unsigned long *)sp;
    int id = -1;
    unsigned char isfg = (fr[0] != 0);   /* x0 = 1: передний план (Ctrl+C его убивает) */
    for (int i = 1; i < MAX_TASKS; i++)
        if (tasks[i].state == T_FREE) { id = i; break; }
    if (id < 0) { fr[0] = (unsigned long)-1; return sp; }
    unsigned long *as = clone_as();
    if (!as) { fr[0] = (unsigned long)-1; return sp; }
    unsigned long base = (unsigned long)stack_area + id * STACK_SLOT;
    unsigned long *cf = (unsigned long *)(base + STACK_SLOT - FRAME_SIZE);
    for (int i = 0; i < FRAME_SIZE / 8; i++) cf[i] = fr[i];
    cf[0] = 0;                                     /* fork() у потомка возвращает 0 */
    tasks[id].sp   = (unsigned long)cf;
    tasks[id].wake = 0;
    tasks[id].as   = as;
    task_img[id]   = task_img[cur];
    fd_fork(id);
    parent[id] = cur;
    fgchild[id] = isfg;
    tasks[id].state = T_RUNNABLE;
    fr[0] = (unsigned long)id;
    return sp;
}

static unsigned long sys_wait(unsigned long sp) {
    unsigned long *fr = (unsigned long *)sp;
    long want = (long)fr[0];
    in_wait[cur] = 0;
    int have = 0;
    for (int i = 1; i < MAX_TASKS; i++) {
        if (parent[i] != cur) continue;
        if (want > 0 && i != want) continue;
        have = 1;
        int s = tasks[i].state;
        if (s == T_ZOMBIE || s == T_DEAD) {
            unsigned long code = exit_code[i];
            if (s == T_DEAD) { as_free(tasks[i].as); tasks[i].as = 0; }
            tasks[i].state = T_FREE;
            parent[i] = 0;
            fr[0] = (unsigned long)i | (code << 16);
            return sp;
        }
    }
    if (!have) { fr[0] = (unsigned long)-1; return sp; }
    if (fr[1] & 1) { fr[0] = 0; return sp; }   /* x1 = 1: не ждать */
    fr[31] -= 4;                                   /* повторить svc после пробуждения */
    in_wait[cur] = 1;
    tasks[cur].state = T_BLOCKED;
    return schedule(sp);
}

/* Ctrl+C: если шелл (или другая задача) ждёт в wait - убить всех её живых потомков */
static int ctrl_c_fork(void) {
    for (int i = 1; i < MAX_TASKS; i++) {
        if (!in_wait[i]) continue;
        kprintf("^C\n");
        for (int j = 1; j < MAX_TASKS; j++) {
            int s = tasks[j].state;
            if (parent[j] == i && s != T_FREE && s != T_DEAD && s != T_ZOMBIE) if (fgchild[j]) kill_task(j);
        }
        return 1;
    }
    return 0;
}

static void ctrl_c(void) { ctrl_c_fork(); }
