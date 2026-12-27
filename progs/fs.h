/* myfs: запись 32 байта: name[0..22], e[23]=тип (0 файл, 1 каталог), start u32 @24, size u32 @28 */
#define NOINL __attribute__((noinline))
struct dir { unsigned sec, n; };   /* корень: sec=1,n=ROOT_N (64 записи); подкаталог: n=1 (16 записей) */
#define ROOT_N 4   /* секторов в корне: 64 записи */

static unsigned rd32(const unsigned char *p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}
static void wr32(unsigned char *p, unsigned v) {
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}
static int dread(long sector, unsigned char *buf) {
    return sys(SYS_DISKREAD, sector, (long)buf) < 0 ? -1 : 0;
}
static int dwrite(long sector, unsigned char *buf) {
    return sys(SYS_DISKWRITE, sector, (long)buf) < 0 ? -1 : 0;
}
static int is_myfs(const unsigned char *s) {
    return s[0] == 'M' && s[1] == 'Y' && s[2] == 'F' && s[3] == 'S';
}
/* барьер в цикле не даёт clang заменить его вызовом memset */
static void zero(unsigned char *p, int n) {
    for (int i = 0; i < n; i++) { p[i] = 0; __asm__ volatile("" ::: "memory"); }
}
static int fs_ok(void) {
    unsigned char sb[512];
    return dread(0, sb) >= 0 && is_myfs(sb);
}
static int name_eq(const unsigned char *e, const char *q, int qn) {
    if (qn <= 0 || qn >= 23) return 0;
    for (int i = 0; i < qn; i++) if (e[i] != (unsigned char)q[i]) return 0;
    return e[qn] == 0;
}
static int name_bad(const char *s, int n) {
    if (n <= 0 || n > 22) return 1;
    if (n == 1 && s[0] == '.') return 1;
    if (n == 2 && s[0] == '.' && s[1] == '.') return 1;
    return 0;
}
static void perr(int r) {
    if (r == -1) say("not found\n");
    else if (r == -2) say("not a directory\n");
    else say("disk error\n");
}
static void aerr(int r) {
    if (r == -1) say("directory full\n");
    else if (r == -2) say("already exists\n");
    else say("disk error\n");
}
static int dir_load(const struct dir *d, unsigned char *buf) {
    for (unsigned k = 0; k < d->n; k++)
        if (dread(d->sec + k, buf + k * 512) < 0) return -1;
    return 0;
}
static int dir_find(const struct dir *d, const unsigned char *buf, const char *name, int n) {
    for (unsigned i = 0; i < 16 * d->n; i++) {
        const unsigned char *e = buf + i * 32;
        if (e[0] && name_eq(e, name, n)) return (int)i;
    }
    return -1;
}
/* следующий компонент пути; возвращает длину, 0 = конец */
static int next_comp(const char **p, const char **start) {
    while (**p == '/') (*p)++;
    *start = *p;
    int n = 0;
    while ((*p)[n] && (*p)[n] != '/') n++;
    *p += n;
    return n;
}
/* открыть каталог по пути ("" = корень): 0 ок, -1 нет, -2 не каталог, -3 диск */
static NOINL int open_dir(const char *path, struct dir *d) {
    unsigned char buf[ROOT_N * 512];
    const char *p = path, *c;
    d->sec = 1; d->n = ROOT_N;
    for (;;) {
        int n = next_comp(&p, &c);
        if (n == 0) return 0;
        if (dir_load(d, buf) < 0) return -3;
        int i = dir_find(d, buf, c, n);
        if (i < 0) return -1;
        const unsigned char *e = buf + i * 32;
        if (e[23] != 1) return -2;
        d->sec = rd32(e + 24); d->n = 1;
    }
}
/* путь -> (каталог-родитель, последнее имя) */
static NOINL int split_path(const char *path, struct dir *d, const char **leaf, int *ln) {
    unsigned char buf[ROOT_N * 512];
    const char *p = path, *c;
    d->sec = 1; d->n = ROOT_N;
    int n = next_comp(&p, &c);
    if (n == 0) return -1;
    for (;;) {
        const char *q = p, *c2;
        int n2 = next_comp(&q, &c2);
        if (n2 == 0) { *leaf = c; *ln = n; return 0; }
        if (dir_load(d, buf) < 0) return -3;
        int i = dir_find(d, buf, c, n);
        if (i < 0) return -1;
        const unsigned char *e = buf + i * 32;
        if (e[23] != 1) return -2;
        d->sec = rd32(e + 24); d->n = 1;
        p = q; c = c2; n = n2;
    }
}
static NOINL int lookup(const char *path, unsigned *start, unsigned *size, int *type) {
    struct dir d;
    const char *leaf;
    int ln;
    int r = split_path(path, &d, &leaf, &ln);
    if (r < 0) return r;
    unsigned char buf[ROOT_N * 512];
    if (dir_load(&d, buf) < 0) return -3;
    int i = dir_find(&d, buf, leaf, ln);
    if (i < 0) return -1;
    const unsigned char *e = buf + i * 32;
    *start = rd32(e + 24); *size = rd32(e + 28); *type = e[23];
    return 0;
}
/* 1 = есть, 0 = нет, -1 = ошибка диска */
static NOINL int dir_has(const struct dir *d, const char *name, int ln) {
    unsigned char buf[ROOT_N * 512];
    if (dir_load(d, buf) < 0) return -1;
    return dir_find(d, buf, name, ln) >= 0;
}
/* создать запись: 0 ок, -1 каталог полон, -2 уже есть, -3 диск */
static NOINL int dir_add(const struct dir *d, const char *name, int ln, int type, unsigned start, unsigned size) {
    unsigned char buf[ROOT_N * 512];
    if (dir_load(d, buf) < 0) return -3;
    if (dir_find(d, buf, name, ln) >= 0) return -2;
    int slot = -1;
    for (unsigned i = 0; i < 16 * d->n; i++) if (buf[i * 32] == 0) { slot = (int)i; break; }
    if (slot < 0) return -1;
    unsigned char *e = buf + slot * 32;
    zero(e, 32);
    for (int k = 0; k < ln; k++) e[k] = name[k];
    e[23] = type;
    wr32(e + 24, start);
    wr32(e + 28, size);
    if (dwrite(d->sec + slot / 16, buf + (slot / 16) * 512) < 0) return -3;
    if (d->sec == 1) {                       /* корень: shell смотрит на счётчик в суперблоке */
        unsigned char sb[512];
        if (dread(0, sb) < 0) return -3;
        if ((unsigned)slot >= rd32(sb + 4)) {
            wr32(sb + 4, slot + 1);
            if (dwrite(0, sb) < 0) return -3;
        }
    }
    return 0;
}
/* первое свободное место на secs секторов, обходя всё дерево каталогов; 0 = нет места.
   adddir=1: ещё и гарантировать, что новый каталог поместится в очередь обхода */
#define MAXQ 32
static NOINL unsigned alloc_sectors(unsigned secs, int adddir) {
    unsigned char sb[512], buf[ROOT_N * 512];
    unsigned q[MAXQ];
    int nq = 0;
    if (dread(0, sb) < 0 || !is_myfs(sb)) return 0;
    unsigned cand = rd32(sb + 12);
    int changed = 1;
    while (changed) {
        changed = 0;
        nq = 0;
        int qi = 0;
        struct dir d;
        d.sec = 1; d.n = ROOT_N;
        for (;;) {
            if (dir_load(&d, buf) < 0) return 0;
            for (unsigned i = 0; i < 16 * d.n; i++) {
                const unsigned char *e = buf + i * 32;
                if (e[0] == 0) continue;
                unsigned st = rd32(e + 24), n = (rd32(e + 28) + 511) / 512;
                if (e[23] == 1) { if (nq >= MAXQ) return 0; q[nq++] = st; }
                if (n == 0) continue;
                if (st < cand + secs && st + n > cand) { cand = st + n; changed = 1; }
            }
            if (qi >= nq) break;
            d.sec = q[qi++]; d.n = 1;
        }
    }
    if (adddir && nq >= MAXQ) return 0;
    return cand;
}
