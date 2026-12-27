#define USE_ARGV
#include "ulib.h"
#include "fs.h"
/* конец занятого места по всему дереву каталогов; 0 = ошибка */
static NOINL unsigned tail_sector(void) {
    unsigned char sb[512], buf[ROOT_N * 512];
    unsigned q[MAXQ];
    int nq = 0, qi = 0;
    if (dread(0, sb) < 0 || !is_myfs(sb)) return 0;
    unsigned top = rd32(sb + 12);
    struct dir d;
    d.sec = 1; d.n = ROOT_N;
    for (;;) {
        if (dir_load(&d, buf) < 0) return 0;
        for (unsigned i = 0; i < 16 * d.n; i++) {
            const unsigned char *e = buf + i * 32;
            if (e[0] == 0) continue;
            unsigned st = rd32(e + 24), n = (rd32(e + 28) + 511) / 512;
            if (e[23] == 1) { if (nq >= MAXQ) return 0; q[nq++] = st; }
            if (st + n > top) top = st + n;
        }
        if (qi >= nq) break;
        d.sec = q[qi++]; d.n = 1;
    }
    return top;
}
static NOINL int dir_update(const struct dir *d, const char *name, int ln, unsigned start, unsigned size) {
    unsigned char buf[ROOT_N * 512];
    if (dir_load(d, buf) < 0) return -1;
    int i = dir_find(d, buf, name, ln);
    if (i < 0) return -1;
    unsigned char *e = buf + i * 32;
    wr32(e + 24, start);
    wr32(e + 28, size);
    return dwrite(d->sec + i / 16, buf + (i / 16) * 512) < 0 ? -1 : 0;
}
/* есть ли свободный слот в каталоге: 1 да, 0 нет, -1 ошибка диска */
static NOINL int dir_room(const struct dir *d) {
    unsigned char buf[ROOT_N * 512];
    if (dir_load(d, buf) < 0) return -1;
    for (unsigned i = 0; i < 16 * d->n; i++) if (buf[i * 32] == 0) return 1;
    return 0;
}
/* первое сохранение создаёт запись, дальше она обновляется */
static NOINL int entry_save(const struct dir *d, const char *name, int ln, unsigned start, unsigned size, int *created) {
    if (*created) return dir_update(d, name, ln, start, size);
    if (dir_add(d, name, ln, 0, start, size) < 0) return -1;
    *created = 1;
    return 0;
}
int prog_main(int argc, char **argv) {
    unsigned char buf[512];
    struct dir d;
    const char *leaf;
    int ln, type = 0, full = 0, created = 0;
    unsigned start = 0, size = 0, total = 0, idx = 0, pos = 0;
    if (argc != 2) { say("usage: edit path\n"); return 1; }
    if (!fs_ok()) { say("no myfs on disk\n"); return 1; }
    int r = split_path(argv[1], &d, &leaf, &ln);
    if (r < 0) { perr(r); return 1; }
    if (name_bad(leaf, ln)) { say("bad name (1-22 chars)\n"); return 1; }
    int ex = lookup(argv[1], &start, &size, &type);
    created = (ex == 0);
    if (ex < -1) { perr(ex); return 1; }
    if (ex == 0 && type == 1) { say("is a directory\n"); return 1; }
    unsigned base = tail_sector();
    if (!base) { say("no space\n"); return 1; }
    zero(buf, 512);
    say("editing "); say(argv[1]); say(": Ctrl+D = save, Ctrl+C = abort\n");
    if (ex == 0) {
        unsigned secs = (size + 511) / 512;
        for (unsigned k = 0; k < secs; k++) {
            if (dread(start + k, buf) < 0) { say("read error\n"); return 1; }
            if (dwrite(base + k, buf) < 0) { say("disk full\n"); return 1; }
            unsigned len = size - k * 512 < 512 ? size - k * 512 : 512;
            for (unsigned o = 0; o < len; o += 128) {
                unsigned c = len - o < 128 ? len - o : 128;
                sys(SYS_WRITE, (long)(buf + o), c);
            }
        }
        if (dir_update(&d, leaf, ln, base, size) < 0) { perr(-3); return 1; }
        total = size; idx = size / 512; pos = size % 512;
        if (pos == 0) zero(buf, 512); else zero(buf + pos, 512 - pos);
    } else {
        r = dir_room(&d);
        if (r < 0) { perr(-3); return 1; }
        if (r == 0) { aerr(-1); return 1; }
    }
    for (;;) {
        long c = sys(SYS_GETC, 0, 0);
        if (c == 4) break;
        if (c < 0) continue;
        if (c == 127 || c == 8) {
            if (pos == 0) continue;
            char last = buf[pos - 1];
            pos--; total--; buf[pos] = 0;
            if (last != '\n') { say("\b \b"); continue; }
            int col = 0, k = (int)pos;
            while (k > 0 && buf[k - 1] != '\n') { k--; col++; }
            say("\033[A\r");
            if (col > 0) { say("\033["); putnum(col); say("C"); }
            continue;
        }
        if (c == '\r') c = '\n';
        if (c < 32 && c != '\n' && c != 9) continue;
        char ch = (char)c;
        sys(SYS_WRITE, (long)&ch, 1);
        buf[pos++] = ch;
        total++;
        if (pos == 512) {
            if (dwrite(base + idx, buf) < 0) { say("\ndisk full\n"); total = idx * 512; pos = 0; full = 1; break; }
            idx++; pos = 0;
            zero(buf, 512);
            if (entry_save(&d, leaf, ln, base, total, &created) < 0) { say("\ndisk error\n"); return 1; }
        }
    }
    if (!full && pos > 0 && dwrite(base + idx, buf) < 0) { say("\ndisk full\n"); total = idx * 512; }
    if (entry_save(&d, leaf, ln, base, total, &created) < 0) { perr(-3); return 1; }
    say("\nsaved "); say(argv[1]); say(": "); putnum(total); say(" bytes, sector "); putnum(base); say("\n");
    return 0;
}
