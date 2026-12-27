/* ---------- Файлы myfs в ядре: чтение (слой 3) и запись (слой 4a) ---------- */
#define FSK_PATH 90
#define KQ 32
#define KBAR() __asm__ volatile("" ::: "memory")
enum { KS_MAGIC = 0, KS_NEXT, KS_SCAN, KS_OK, KS_ERR };
enum { WS_RESOLVE = 0, WS_SB, WS_SCAN, WS_READY, WS_DATA, WS_CSCAN, WS_CPUT, WS_CSB, WS_DONE, WS_ERR, WS_AFIND, WS_ACOPY };
struct kfile {
    int refs;                       /* 0 = слот свободен */
    int stage;
    int poff;                       /* позиция в path после разобранных компонентов */
    int cs, cn, last;               /* текущий компонент: начало, длина, последний ли */
    unsigned dsec, dn, dk;          /* каталог: первый сектор, число секторов, текущий */
    unsigned start, size, pos;      /* найденный файл и смещение чтения */
    unsigned bsec; int bvalid;      /* какой сектор лежит в buf */
    int wr;                         /* 1 = открыт на запись (разбор до родительского каталога) */
    char path[FSK_PATH];
    unsigned char buf[512];
};
static struct kfile kfiles[NFILE];
/* единственный писатель */
static struct {
    int on, idx, stage, final, sbw;
    unsigned psec, pn;              /* родительский каталог */
    unsigned cand, first, secs, total;
    unsigned fill;
    unsigned dsec, dn, dk;          /* обход каталогов при поиске хвоста */
    unsigned q[KQ]; int nq, qi;
    int slot, dup, dupi, dupt, ow, ap; unsigned ostart, osize, apos;
    unsigned char data[768];
} kw;
static unsigned kf_rd32(const unsigned char *p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}
static void kf_wr32(unsigned char *p, unsigned v) {
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}
static void fsk_ref(int i)   { kfiles[i].refs++; }
static void fsk_unref(int i) {
    if (kfiles[i].refs > 0 && --kfiles[i].refs == 0 && kw.on && kw.idx == i) kw.on = 0;
}
/* 1 = сектор в f->buf, 0 = надо блокироваться, -1 = ошибка */
static int fsk_load(struct kfile *f, unsigned sec) {
    if (f->bvalid && f->bsec == sec) return 1;
    if (!blk_ready() || sec >= blk_capacity()) return -1;
    if (disk_state == D_IDLE) {
        if (blk_start(sec, 0) < 0) return -1;
        disk_state = D_PENDING;
        disk_owner = cur;
        return 0;
    }
    if (disk_owner == cur && disk_state == D_DONE) {
        int ok = blk_status() == 0;
        if (ok) {
            const unsigned char *d = blk_data();
            for (int i = 0; i < 512; i++) f->buf[i] = d[i];
            f->bsec = sec; f->bvalid = 1;
        }
        disk_state = D_IDLE;
        wake_blocked();
        return ok ? 1 : -1;
    }
    return 0;
}
/* запись сектора из src: 1 = готово, 0 = блокироваться, -1 = ошибка */
static int fsk_wio(unsigned sec, const unsigned char *src) {
    if (!blk_ready() || sec >= blk_capacity()) return -1;
    if (disk_state == D_IDLE) {
        unsigned char *d = blk_buf();
        for (int i = 0; i < 512; i++) { d[i] = src[i]; KBAR(); }
        if (blk_start(sec, 1) < 0) return -1;
        disk_state = D_PENDING;
        disk_owner = cur;
        return 0;
    }
    if (disk_owner == cur && disk_state == D_DONE) {
        int ok = blk_status() == 0;
        disk_state = D_IDLE;
        wake_blocked();
        return ok ? 1 : -1;
    }
    return 0;
}
/* разбор пути; 1 = готово, 0 = блокироваться, -1 = ошибка.
   Чтение: файл найден (start, size). Запись (f->wr): остановка в родительском каталоге (dsec, dn), имя в path[cs..cs+cn) */
static int fsk_resolve(struct kfile *f) {
    for (;;) {
        switch (f->stage) {
        case KS_MAGIC: {
            int r = fsk_load(f, 0);
            if (r == 0) return 0;
            if (r < 0 || !(f->buf[0] == 'M' && f->buf[1] == 'Y' && f->buf[2] == 'F' && f->buf[3] == 'S')) { f->stage = KS_ERR; break; }
            f->dsec = 1; f->dn = 4; f->poff = 0; f->stage = KS_NEXT;
            break;
        }
        case KS_NEXT: {
            int p = f->poff;
            while (f->path[p] == '/') p++;
            int n = 0;
            while (f->path[p + n] && f->path[p + n] != '/') n++;
            if (n == 0 || n > 22) { f->stage = KS_ERR; break; }
            int q = p + n;
            while (f->path[q] == '/') q++;
            f->cs = p; f->cn = n; f->last = (f->path[q] == 0);
            if (f->last && f->wr) {
                if ((n == 1 && f->path[p] == '.') || (n == 2 && f->path[p] == '.' && f->path[p + 1] == '.')) { f->stage = KS_ERR; break; }
                f->stage = KS_OK;
                break;
            }
            f->poff = p + n; f->dk = 0; f->stage = KS_SCAN;
            break;
        }
        case KS_SCAN: {
            int r = fsk_load(f, f->dsec + f->dk);
            if (r == 0) return 0;
            if (r < 0) { f->stage = KS_ERR; break; }
            int hit = -1;
            for (int i = 0; i < 16; i++) {
                const unsigned char *e = f->buf + i * 32;
                if (e[0] == 0) continue;
                int ok = 1;
                for (int k = 0; k < f->cn; k++)
                    if (e[k] != (unsigned char)f->path[f->cs + k]) { ok = 0; break; }
                if (ok && e[f->cn] == 0) { hit = i; break; }
            }
            if (hit >= 0) {
                const unsigned char *e = f->buf + hit * 32;
                if (f->last) {
                    if (e[23] == 1) { f->stage = KS_ERR; break; }     /* каталог */
                    f->start = kf_rd32(e + 24); f->size = kf_rd32(e + 28); f->pos = 0;
                    f->stage = KS_OK;
                    break;
                }
                if (e[23] != 1) { f->stage = KS_ERR; break; }         /* середина пути не каталог */
                f->dsec = kf_rd32(e + 24); f->dn = 1; f->stage = KS_NEXT;
                break;
            }
            if (++f->dk >= f->dn) f->stage = KS_ERR;                  /* не нашли */
            break;
        }
        case KS_OK: return 1;
        default: return -1;
        }
    }
}
static unsigned long fsk_read(unsigned long sp, int i, unsigned long p, unsigned long n) {
    unsigned long *fr = (unsigned long *)sp;
    struct kfile *f = &kfiles[i];
    if (f->wr) { fr[0] = (unsigned long)-1; return sp; }
    int r = fsk_resolve(f);
    if (r == 0) return fd_block(sp);
    if (r < 0) { fr[0] = (unsigned long)-1; return sp; }
    if (n == 0 || f->pos >= f->size) { fr[0] = 0; return sp; }
    r = fsk_load(f, f->start + f->pos / 512);
    if (r == 0) return fd_block(sp);
    if (r < 0) { fr[0] = (unsigned long)-1; return sp; }
    unsigned off = f->pos % 512, k = 512 - off;
    if (k > f->size - f->pos) k = f->size - f->pos;
    if (k > n) k = (unsigned)n;
    volatile unsigned char *u = (volatile unsigned char *)p;     /* TTBR0 вызывающей задачи */
    for (unsigned j = 0; j < k; j++) u[j] = f->buf[off + j];
    f->pos += k;
    fr[0] = k;
    return sp;
}
/* Автомат писателя. 1 = готов (final=0: можно копировать данные; final=1: всё записано, запись в каталоге создана),
   0 = блокироваться, -1 = ошибка. Каждая стадия повторяема после пробуждения. */
static int fsk_wstep(struct kfile *f) {
    for (;;) {
        switch (kw.stage) {
        case WS_RESOLVE: {
            int r = fsk_resolve(f);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            kw.psec = f->dsec; kw.pn = f->dn;
            kw.stage = WS_SB;
            break;
        }
        case WS_SB: {
            int r = fsk_load(f, 0);
            if (r == 0) return 0;
            if (r < 0 || !(f->buf[0] == 'M' && f->buf[1] == 'Y' && f->buf[2] == 'F' && f->buf[3] == 'S')) { kw.stage = WS_ERR; break; }
            kw.cand = kf_rd32(f->buf + 12);
            kw.dsec = 1; kw.dn = 4; kw.dk = 0; kw.nq = 0; kw.qi = 0;
            kw.stage = WS_SCAN;
            break;
        }
        case WS_SCAN: {                       /* хвост = конец самого дальнего файла или каталога */
            int r = fsk_load(f, kw.dsec + kw.dk);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            for (int i = 0; i < 16; i++) {
                const unsigned char *e = f->buf + i * 32;
                if (e[0] == 0) continue;
                unsigned st = kf_rd32(e + 24), n = (kf_rd32(e + 28) + 511) / 512;
                if (e[23] == 1) {
                    if (kw.nq >= KQ) { kw.stage = WS_ERR; break; }
                    kw.q[kw.nq++] = st;
                    if (n == 0) n = 1;
                }
                if (n && st + n > kw.cand) kw.cand = st + n;
            }
            if (kw.stage == WS_ERR) break;
            if (++kw.dk >= kw.dn) {
                if (kw.qi < kw.nq) { kw.dsec = kw.q[kw.qi++]; kw.dn = 1; kw.dk = 0; }
                else { kw.first = kw.cand; kw.secs = 0; kw.dk = 0; kw.stage = kw.ap ? WS_AFIND : WS_READY; }
            }
            break;
        }
        case WS_READY:
            if (kw.fill >= 512 || (kw.final && kw.fill > 0)) {
                for (unsigned i = kw.fill; i < 512; i++) { kw.data[i] = 0; KBAR(); }
                kw.stage = WS_DATA;
                break;
            }
            if (kw.apos < kw.osize) { kw.stage = WS_ACOPY; break; } if (kw.final) { kw.stage = WS_CSCAN; kw.dk = 0; kw.slot = -1; kw.dup = 0; break; }
            return 1;
        case WS_DATA: {
            int r = fsk_wio(kw.first + kw.secs, kw.data);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            kw.secs++;
            if (kw.fill >= 512) {
                unsigned rest = kw.fill - 512;
                for (unsigned i = 0; i < rest; i++) { kw.data[i] = kw.data[512 + i]; KBAR(); }
                kw.fill = rest;
            } else kw.fill = 0;
            kw.stage = WS_READY;
            break;
        }
        case WS_CSCAN: {                      /* родительский каталог: нет ли такого имени, где свободная запись */
            int r = fsk_load(f, kw.psec + kw.dk);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            for (int i = 0; i < 16; i++) {
                const unsigned char *e = f->buf + i * 32;
                if (e[0] == 0) { if (kw.slot < 0) kw.slot = (int)(kw.dk * 16 + i); continue; }
                int same = 1;
                for (int k = 0; k < f->cn; k++)
                    if (e[k] != (unsigned char)f->path[f->cs + k]) { same = 0; break; }
                if (same && e[f->cn] == 0) { kw.dup = 1; kw.dupi = (int)(kw.dk * 16 + i); kw.dupt = e[23]; }
            }
            if (kw.dup) { if (kw.ow && !kw.dupt) { kw.slot = kw.dupi; kw.stage = WS_CPUT; } else kw.stage = WS_ERR; break; }
            if (++kw.dk >= kw.pn) kw.stage = kw.slot < 0 ? WS_ERR : WS_CPUT;
            break;
        }
        case WS_CPUT: {
            unsigned k = (unsigned)kw.slot / 16;
            int r = fsk_load(f, kw.psec + k);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            unsigned char *e = f->buf + ((unsigned)kw.slot % 16) * 32;
            for (int i = 0; i < 32; i++) { e[i] = 0; KBAR(); }
            for (int i = 0; i < f->cn; i++) e[i] = (unsigned char)f->path[f->cs + i];
            e[23] = 0;
            kf_wr32(e + 24, kw.first);
            kf_wr32(e + 28, kw.total);
            r = fsk_wio(kw.psec + k, f->buf);
            if (r == 0) return 0;
            if (r < 0) { f->bvalid = 0; kw.stage = WS_ERR; break; }
            kw.stage = (kw.psec == 1) ? WS_CSB : WS_DONE;     /* корень: счётчик записей в суперблоке */
            break;
        }
        case WS_CSB: {
            int r = fsk_load(f, 0);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            if (!kw.sbw) {
                if ((unsigned)kw.slot < kf_rd32(f->buf + 4)) { kw.stage = WS_DONE; break; }
                kf_wr32(f->buf + 4, (unsigned)kw.slot + 1);
                kw.sbw = 1;
            }
            r = fsk_wio(0, f->buf);
            if (r == 0) return 0;
            kw.sbw = 0;
            if (r < 0) { f->bvalid = 0; kw.stage = WS_ERR; break; }
            kw.stage = WS_DONE;
            break;
        }
        case WS_DONE: return 1;
        case WS_AFIND: {                      /* дописывание: найти старую запись */
            int r = fsk_load(f, kw.psec + kw.dk);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            int hit = -1;
            for (int i = 0; i < 16; i++) {
                const unsigned char *e = f->buf + i * 32;
                if (e[0] == 0) continue;
                int same = 1;
                for (int k = 0; k < f->cn; k++)
                    if (e[k] != (unsigned char)f->path[f->cs + k]) { same = 0; break; }
                if (same && e[f->cn] == 0) { hit = i; break; }
            }
            if (hit >= 0) {
                const unsigned char *e = f->buf + hit * 32;
                if (e[23] != 0) { kw.stage = WS_ERR; break; }
                kw.ostart = kf_rd32(e + 24); kw.osize = kf_rd32(e + 28);
                kw.apos = 0; kw.total = kw.osize;
                kw.stage = WS_ACOPY;
                break;
            }
            if (++kw.dk >= kw.pn) { kw.osize = 0; kw.stage = WS_READY; }
            break;
        }
        case WS_ACOPY: {                      /* копия старого файла в kw.data по сектору (fill == 0) */
            if (kw.apos >= kw.osize) { kw.stage = WS_READY; break; }
            int r = fsk_load(f, kw.ostart + kw.apos / 512);
            if (r == 0) return 0;
            if (r < 0) { kw.stage = WS_ERR; break; }
            unsigned k = kw.osize - kw.apos;
            if (k > 512) k = 512;
            for (unsigned j = 0; j < k; j++) { kw.data[j] = f->buf[j]; KBAR(); }
            kw.fill = k; kw.apos += k;
            kw.stage = WS_READY;
            break;
        }
        default: return -1;
        }
    }
}
/* write в файл: число байт, -1 ошибка, FD_BLOCK = повторить после пробуждения */
static long fsk_write(int i, unsigned long p, unsigned long n) {
    struct kfile *f = &kfiles[i];
    if (!f->wr || !kw.on || kw.idx != i) return -1;
    if (n > 256) n = 256;
    if (n && !user_range_ok(p, n)) return -1;
    kw.final = 0;
    int r = fsk_wstep(f);
    if (r == 0) return FD_BLOCK;
    if (r < 0) return -1;
    if (kw.total + (unsigned)n < kw.total) return -1;
    const volatile unsigned char *u = (const volatile unsigned char *)p;
    for (unsigned long j = 0; j < n; j++) kw.data[kw.fill + j] = u[j];
    kw.fill += (unsigned)n;
    kw.total += (unsigned)n;
    return (long)n;
}
/* перед закрытием последней ссылки на файл для записи: 1 = можно закрывать (*res: 0 или -1), 0 = блокироваться */
static int fsk_closing(int t, int *res) {
    *res = 0;
    if (t < FD_FILE0) return 1;
    int i = t - FD_FILE0;
    struct kfile *f = &kfiles[i];
    if (!f->wr || f->refs != 1 || !kw.on || kw.idx != i) return 1;
    kw.final = 1;
    int r = fsk_wstep(f);
    if (r == 0) return 0;
    if (r < 0) *res = -1;
    return 1;
}
/* flags: 0 чтение, 1 запись (новый файл) */
static long fsk_open(unsigned long path, unsigned long flags) {
    if (flags > 3) return -1;
    if (flags && kw.on) return -1;                          /* один писатель */
    int slot = -1, idx = -1;
    for (int i = 0; i < NFD; i++) if (fdt[cur][i] == FD_NONE) { slot = i; break; }
    for (int i = 0; i < NFILE; i++) if (kfiles[i].refs == 0) { idx = i; break; }
    if (slot < 0 || idx < 0) return -1;
    struct kfile *f = &kfiles[idx];
    volatile const char *u = (volatile const char *)path;
    int n = 0;
    for (;;) {
        if (n >= FSK_PATH - 1 || !user_range_ok(path + n, 1)) return -1;
        char c = u[n];
        if (c == 0) break;
        f->path[n++] = c;
    }
    if (n == 0) return -1;
    f->path[n] = 0;
    f->refs = 1; f->stage = KS_MAGIC; f->poff = 0;
    f->pos = 0; f->size = 0; f->start = 0; f->bvalid = 0; f->bsec = 0;
    f->wr = (int)flags;
    if (flags) {
        kw.on = 1; kw.idx = idx; kw.stage = WS_RESOLVE; kw.final = 0; kw.sbw = 0;
        kw.total = 0; kw.fill = 0; kw.secs = 0; kw.ow = (flags >= 2); kw.ap = (flags == 3); kw.apos = 0; kw.osize = 0;
    }
    fdt[cur][slot] = (unsigned char)(FD_FILE0 + idx);
    return slot;
}
