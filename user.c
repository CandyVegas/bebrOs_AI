#define UTEXT __attribute__((section(".user.text"), noinline))
#define UFUNC static __attribute__((section(".user.text")))
#define URO   __attribute__((section(".user.rodata")))

enum { SYS_WRITE = 1, SYS_EXIT, SYS_TICKS, SYS_SLEEP, SYS_YIELD, SYS_GETC, SYS_SPAWN, SYS_INFO, SYS_DISKREAD, SYS_DISKWRITE, SYS_XBEGIN, SYS_XPUT, SYS_XGO, SYS_KILL, SYS_XARGS, SYS_READ, SYS_FDWRITE, SYS_CLOSE, SYS_DUP, SYS_PIPE, SYS_DUP2, SYS_XFD, SYS_ISATTY, SYS_OPEN, SYS_FORK, SYS_WAIT, SYS_XEXEC };

static inline __attribute__((always_inline))
long sys(long n, long a, long b) {
    register long x8 asm("x8") = n;
    register long x0 asm("x0") = a;
    register long x1 asm("x1") = b;
    asm volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1) : "memory");
    return x0;
}

#define PUTS(lit) do { static const char _s[] URO = lit; \
                       sys(SYS_WRITE, (long)_s, sizeof(_s) - 1); } while (0)
#define EQ(s, lit) ({ static const char _l[] URO = lit; ueq((s), _l); })

UFUNC int ueq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

UFUNC long uatoi(const char *s) {
    long v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    return v;
}

UFUNC void unum(unsigned long v) {
    char t[24], o[24];
    int i = 0, j = 0;
    do { t[i++] = '0' + v % 10; v /= 10; } while (v);
    while (i) o[j++] = t[--i];
    sys(SYS_WRITE, (long)o, j);
}

UFUNC void uhex(unsigned long v) {
    char o[10];
    o[0] = '0'; o[1] = 'x';
    for (int i = 0; i < 8; i++) {
        int d = (v >> (28 - 4 * i)) & 15;
        o[2 + i] = d < 10 ? '0' + d : 'a' + d - 10;
    }
    sys(SYS_WRITE, (long)o, 10);
}

UFUNC char *usplit(char *s) {
    while (*s && *s != ' ') s++;
    if (*s) { *s++ = 0; while (*s == ' ') s++; }
    return s;
}

#include "udisk.inc"
#include "fs.inc"
#define UBAR() __asm__ volatile("" ::: "memory")
UFUNC void ucopy(char *d, const char *s) {
    while ((*d = *s++)) { d++; UBAR(); }
}
UFUNC void uputs(const char *s) { sys(SYS_WRITE, (long)s, fs_slen(s, 0)); }
/* cwd: "/" или "/a/b". out: нормализованный абсолютный путь. Длина или -1 */
UFUNC int upath(const char *cwd, const char *arg, char *out, int max) {
    int n = 0;
    if (*arg != '/') {
        while (cwd[n]) { if (n >= max - 1) return -1; out[n] = cwd[n]; n++; }
        if (n == 1) n = 0;
    }
    const char *p = arg;
    for (;;) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *c = p;
        int l = 0;
        while (p[l] && p[l] != '/') l++;
        p += l;
        if (l == 1 && c[0] == '.') continue;
        if (l == 2 && c[0] == '.' && c[1] == '.') {
            while (n > 0 && out[n - 1] != '/') n--;
            if (n > 0) n--;
            continue;
        }
        if (l > 22 || n + 1 + l >= max) return -1;
        out[n++] = '/';
        for (int i = 0; i < l; i++) { out[n++] = c[i]; UBAR(); }
    }
    if (n == 0) out[n++] = '/';
    out[n] = 0;
    return n;
}
/* 0 каталог, -1 нет, -2 не каталог, -3 диск */
UFUNC int uisdir(const char *path) {
    unsigned char buf[512];
    unsigned sec = 1, cnt = 4;
    const char *p = path;
    for (;;) {
        while (*p == '/') p++;
        if (!*p) return 0;
        const char *c = p;
        int l = 0;
        while (p[l] && p[l] != '/') l++;
        p += l;
        int f = -1;
        for (unsigned k = 0; k < cnt && f < 0; k++) {
            if (fs_read(sec + k, buf) < 0) return -3;
            for (int i = 0; i < 16; i++) {
                const unsigned char *e = buf + i * 32;
                if (e[0] && fs_nameeq(e, c, l)) { f = i; break; }
            }
        }
        if (f < 0) return -1;
        const unsigned char *e = buf + f * 32;
        if (e[23] != 1) return -2;
        sec = fs_rd32(e + 24); cnt = 1;
    }
}
/* 1: все аргументы без '-' это пути; 0: не трогать */
UFUNC int upmode(const char *cmd) {
    if (EQ(cmd, "ls") || EQ(cmd, "cat") || EQ(cmd, "rm") || EQ(cmd, "wc") ||
        EQ(cmd, "mkdir") || EQ(cmd, "edit") || EQ(cmd, "cp")) return 1;
    return 0;
}
/* собрать командную строку с абсолютными путями; длина или -1 */
UFUNC int ubuild(const char *cmd, const char *arg, const char *cwd, char *line, int max, int mode) {
    char tok[100], path[100];
    int n = fs_slen(cmd, 0);
    if (n >= max) return -1;
    for (int i = 0; i < n; i++) { line[i] = cmd[i]; UBAR(); }
    const char *p = arg;
    for (;;) {
        while (*p == ' ') p++;
        if (!*p) break;
        int l = 0;
        while (p[l] && p[l] != ' ') l++;
        if (n + 1 >= max) return -1;
        line[n++] = ' ';
        const char *src = p;
        int sl = l;
        if (p[0] != '-') {
            if (l >= 100) return -1;
            for (int i = 0; i < l; i++) { tok[i] = p[i]; UBAR(); }
            tok[l] = 0;
            sl = upath(cwd, tok, path, 100);
            if (sl < 0) return -1;
            src = path;
        }
        if (n + sl >= max) return -1;
        for (int i = 0; i < sl; i++) { line[n + i] = src[i]; UBAR(); }
        n += sl;
        p += l;
    }
    line[n] = 0;
    return n;
}
UFUNC void run_cmd(char *cmd, char *cwd);
UFUNC void ap(char *d, int *k, char c) { d[(*k)++] = c; }
/* 0 файл, -1 нет, -2 каталог, -3 диск */
UFUNC int ufile(const char *path) {
    unsigned char buf[512];
    unsigned sec = 1, cnt = 4;
    const char *p = path;
    for (;;) {
        while (*p == '/') p++;
        if (!*p) return -2;
        const char *c = p;
        int l = 0;
        while (p[l] && p[l] != '/') l++;
        p += l;
        int f = -1;
        for (unsigned k = 0; k < cnt && f < 0; k++) {
            if (fs_read(sec + k, buf) < 0) return -3;
            for (int i = 0; i < 16; i++) {
                const unsigned char *e = buf + i * 32;
                if (e[0] && fs_nameeq(e, c, l)) { f = i; break; }
            }
        }
        if (f < 0) return -1;
        const unsigned char *e = buf + f * 32;
        while (*p == '/') p++;
        if (!*p) return e[23] == 1 ? -2 : 0;
        if (e[23] != 1) return -1;
        sec = fs_rd32(e + 24); cnt = 1;
    }
}
static inline __attribute__((always_inline))
long sys3(long n, long a, long b, long c) {
    register long x8 asm("x8") = n;
    register long x0 asm("x0") = a;
    register long x1 asm("x1") = b;
    register long x2 asm("x2") = c;
    asm volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}
/* ---------- запуск через fork/exec/wait ---------- */
UFUNC __attribute__((noreturn)) void uexit(long c) { sys(SYS_EXIT, c, 0); for (;;) ; }
UFUNC void uclose2(int in, int out) {
    if (in >= 0) sys(SYS_CLOSE, in, 0);
    if (out >= 0 && sys(SYS_CLOSE, out, 0) < 0) PUTS("write failed\n");
}
#define UFAIL(msg) do { PUTS(msg); uclose2(*in, *out); return -1; } while (0)
/* убрать из cmd перенаправления; открыть файлы: *in (для <), *out (для > и >>) */
UFUNC int uredir(char *cmd, char *cwd, int *in, int *out) {
    char name[100], path[100], z[4];
    char *cut = 0, *p = cmd;
    *in = -1; *out = -1;
    while (*p) {
        if (*p != 60 && *p != 62) { p++; continue; }
        char kind = *p++;
        int app = 0, l = 0, r, fd;
        if (!cut) cut = p - 1;
        if (kind == 62 && *p == 62) { app = 1; p++; }
        while (*p == ' ') p++;
        while (p[l] && p[l] != ' ' && p[l] != 60 && p[l] != 62) l++;
        if (l == 0 || l >= 99) UFAIL("usage: cmd < file > file\n");
        for (int i = 0; i < l; i++) { name[i] = p[i]; UBAR(); }
        name[l] = 0;
        p += l;
        if (kind == 60 ? *in >= 0 : *out >= 0) UFAIL("only one < and one > supported\n");
        if (upath(cwd, name, path, 100) < 0 || fs_slen(path, 0) > 89) UFAIL("path too long\n");
        r = ufile(path);
        if (kind == 60) {
            if (r == -1) UFAIL("not found\n");
            if (r == -2) UFAIL("is a directory\n");
            if (r < 0)   UFAIL("disk error\n");
            fd = (int)sys(SYS_OPEN, (long)path, 0);
            if (fd < 0) UFAIL("cannot open (too many open files?)\n");
            *in = fd;
        } else {
            if (r == -2) UFAIL("is a directory\n");
            if (r != -1 && r != 0) UFAIL("disk error\n");
            fd = (int)sys(SYS_OPEN, (long)path, r == 0 ? (app ? 3 : 2) : 1);
            if (fd < 0) UFAIL("cannot open (too many open files, or another write in progress)\n");
            if (sys3(SYS_FDWRITE, fd, (long)z, 0) < 0) {
                sys(SYS_CLOSE, fd, 0);
                UFAIL("cannot create file (no such directory?)\n");
            }
            *out = fd;
        }
    }
    if (cut) {
        while (cut > cmd && cut[-1] == ' ') cut--;
        *cut = 0;
        if (cut == cmd) UFAIL("usage: cmd < file > file\n");
    }
    return 0;
}
/* команда -> строка с абсолютными путями (cmd или line); 0 = ошибка */
UFUNC char *ucmdline(char *cmd, char *cwd, char *line) {
    char *arg = usplit(cmd);
    int mode = upmode(cmd);
    int root = cwd[1] == 0;
    if (mode == 0 || root) {
        int cl = fs_slen(cmd, 0);
        if (arg > cmd + cl) cmd[cl] = 32;
        return cmd;
    }
    if (!*arg && EQ(cmd, "ls")) arg = cwd;
    if (ubuild(cmd, arg, cwd, line, 201, mode) < 0) { PUTS("command too long\n"); return 0; }
    return line;
}
/* код потомка: загрузить образ (ошибки - на консоль), перенаправить fd, XEXEC */
UFUNC __attribute__((noreturn)) void ufs_child(const char *arg, int in, int out, int cl1, int cl2) {
    unsigned char sec[512];
    int qn = fs_slen(arg, 1);
    int al = fs_slen(arg, 0);
    unsigned start = 0, size = 0;
    if (qn == 0) uexit(127);
    if (al > 200) { PUTS("command too long\n"); uexit(126); }
    int r = fs_find(arg, qn, &start, &size);
    if (r == -2) { PUTS("no myfs on disk\n"); uexit(126); }
    if (r < 0)   { PUTS("not found\n"); uexit(127); }
    if (sys(SYS_XBEGIN, size, 0) < 0) { PUTS("cannot load (empty or > 64 KiB)\n"); uexit(126); }
    for (unsigned off = 0; off < size; off += 512) {
        if (fs_read(start + off / 512, sec) < 0 || sys(SYS_XPUT, off, (long)sec) < 0) {
            PUTS("load error\n"); uexit(126);
        }
    }
    if (sys(SYS_XARGS, (long)arg, al) < 0) { PUTS("bad arguments\n"); uexit(126); }
    if (in >= 0)  sys(SYS_DUP2, in, 0);      /* udup2: (старый, новый) */
    if (out >= 0) sys(SYS_DUP2, out, 1);
    if (cl1 >= 0) sys(SYS_CLOSE, cl1, 0);
    if (cl2 >= 0) sys(SYS_CLOSE, cl2, 0);
    sys(SYS_XEXEC, 0, 0);
    PUTS("cannot exec\n");
    uexit(126);
}
/* pid потомка (в родителе) или -1 */
UFUNC long uspawn(const char *line, int in, int out, int cl1, int cl2) {
    long pid = sys(SYS_FORK, 1, 0);
    if (pid != 0) return pid;
    ufs_child(line, in, out, cl1, cl2);
}
UFUNC void uwait1(long pid, int verbose) {
    long r = sys(SYS_WAIT, pid, 0);
    if (r < 0 || !verbose) return;
    long code = r >> 16;
    if (code == 256) PUTS("killed\n");
    else if (code != 0 && code != 126 && code != 127) { PUTS("exit code "); unum(code); PUTS("\n"); }
}
UFUNC void urun1(const char *line) {
    long p = uspawn(line, -1, -1, -1, -1);
    if (p < 0) { PUTS("cannot fork (no free task slot?)\n"); return; }
    uwait1(p, 1);
}
/* строка с <, >, >> и не более чем одним | */
UFUNC void run_job(char *cmd, char *cwd) {
    char line1[201], line2[201];
    char *right = 0, *s1, *s2 = 0;
    int in1, out1, in2 = -1, out2 = -1;
    volatile int f[2];
    long p1 = -1, p2 = -1;
    while (*cmd == ' ') cmd++;
    for (char *q = cmd; *q; q++)
        if (*q == 124) {
            if (right) { PUTS("only one | supported\n"); return; }
            right = q;
        }
    if (right) {
        char *e = right;
        *right++ = 0;
        while (e > cmd && e[-1] == ' ') *--e = 0;
        while (*right == ' ') right++;
        if (!*cmd || !*right) { PUTS("usage: a | b\n"); return; }
    }
    if (uredir(cmd, cwd, &in1, &out1) < 0) return;
    if (right && uredir(right, cwd, &in2, &out2) < 0) { uclose2(in1, out1); return; }
    s1 = ucmdline(cmd, cwd, line1);
    if (s1 && right) s2 = ucmdline(right, cwd, line2);
    if (!s1 || (right && !s2)) { uclose2(in1, out1); uclose2(in2, out2); return; }
    if (right) {
        if (sys(SYS_PIPE, (long)&f[0], 0) < 0) {
            PUTS("cannot create pipe\n");
            uclose2(in1, out1); uclose2(in2, out2);
            return;
        }
        p1 = uspawn(s1, in1, out1 >= 0 ? out1 : f[1], f[0], f[1]);
        sys(SYS_CLOSE, f[1], 0);
        if (p1 >= 0) p2 = uspawn(s2, in2 >= 0 ? in2 : f[0], out2, f[0], -1);
        sys(SYS_CLOSE, f[0], 0);
    } else {
        p1 = uspawn(s1, in1, out1, -1, -1);
    }
    if (p1 < 0 || (right && p2 < 0)) PUTS("cannot fork (no free task slot?)\n");
    if (p1 >= 0) uwait1(p1, !right);
    if (p2 >= 0) uwait1(p2, 1);
    uclose2(in1, out1);
    uclose2(in2, out2);
}
/* ---------- фон и сбор завершившихся потомков ---------- */
UFUNC void ubg(const char *line) {
    long pid = sys(SYS_FORK, 0, 0);          /* x0 = 0: не передний план, Ctrl+C не трогает */
    if (pid < 0) { PUTS("cannot fork (no free task slot?)\n"); return; }
    if (pid == 0) ufs_child(line, -1, -1, -1, -1);
    PUTS("started task "); unum(pid); PUTS("\n");
}
UFUNC void ureap(void) {
    for (;;) {
        long r = sys(SYS_WAIT, -1, 1);       /* x1 = 1: не ждать */
        if (r <= 0) return;
        long code = r >> 16;
        PUTS("[task "); unum(r & 0xffff);
        if (code == 256) PUTS(" killed]\n");
        else { PUTS(" exited, code "); unum(code); PUTS("]\n"); }
    }
}
UFUNC void run_cmd(char *cmd, char *cwd) {
    for (char *q = cmd; *q; q++) if (*q == 60 || *q == 62 || *q == 124) { run_job(cmd, cwd); return; }
    char *arg = usplit(cmd);
    if (EQ(cmd, "help")) {
        PUTS("built-in: help uptime sleep N mem ps mmu disk N kill N cd path pwd exit\n");
        PUTS("run name [args] (wait) | exec name [args] (background)\n");
        PUTS("any other word runs a program from disk: ls, cat, echo, count, ...\n");
    }
    else if (EQ(cmd, "uptime")) {
        long t = sys(SYS_TICKS, 0, 0);
        PUTS("up "); unum(t / 100); PUTS(".");
        if (t % 100 < 10) PUTS("0");
        unum(t % 100); PUTS(" s\n");
    }
    else if (EQ(cmd, "sleep")) {
        long n = uatoi(arg);
        PUTS("sleeping...\n");
        sys(SYS_SLEEP, n * 100, 0);
        PUTS("woke up\n");
    }
    else if (EQ(cmd, "mem")) sys(SYS_INFO, 0, 0);
    else if (EQ(cmd, "ps"))  sys(SYS_INFO, 1, 0);
    else if (EQ(cmd, "mmu")) sys(SYS_INFO, 2, 0);
    else if (EQ(cmd, "disk")) udisk(uatoi(arg));
    else if (EQ(cmd, "exec")) { if (*arg) ubg(arg); else PUTS("usage: run|exec name [args...]\n"); }
    else if (EQ(cmd, "run")) { if (*arg) urun1(arg); else PUTS("usage: run|exec name [args...]\n"); }
    else if (EQ(cmd, "kill")) { if (sys(SYS_KILL, uatoi(arg), 0) < 0) PUTS("no such task\n"); else PUTS("ok\n"); }
    else if (EQ(cmd, "exit")) sys(SYS_EXIT, 0, 0);
    else if (EQ(cmd, "pwd")) { uputs(cwd); PUTS("\n"); }
    else if (EQ(cmd, "cd")) {
        char np[100];
        int r;
        arg[fs_slen(arg, 1)] = 0;
        if (!*arg) { np[0] = '/'; np[1] = 0; r = 0; }
        else r = upath(cwd, arg, np, 100) < 0 ? -4 : 0;
        if (r == 0) r = uisdir(np);
        if (r == 0) ucopy(cwd, np);
        else if (r == -1) PUTS("not found\n");
        else if (r == -2) PUTS("not a directory\n");
        else if (r == -4) PUTS("path too long\n");
        else PUTS("disk error\n");
    }
    else if (!*cmd) { }
    else {
        int mode = upmode(cmd);
        int root = cwd[1] == 0;
        if (mode == 0 || root) {
            int cl = fs_slen(cmd, 0);
            if (arg > cmd + cl) cmd[cl] = 32;
            urun1(cmd);
        } else {
            char line[201];
            if (!*arg && EQ(cmd, "ls")) arg = cwd;
            if (ubuild(cmd, arg, cwd, line, 201, mode) < 0) PUTS("command too long\n");
            else urun1(line);
        }
    }
}
UTEXT void user_shell(long arg) {
    char buf[64];
    char cwd[100];
    int n = 0;
    (void)arg;
    cwd[0] = '/'; cwd[1] = 0;
    PUTS("\nMyOS shell (EL0). Type 'help'.\n");
    ureap(); uputs(cwd); PUTS("> ");
    for (;;) {
        char c = (char)sys(SYS_GETC, 0, 0);
        if (c == '\r' || c == '\n') {
            buf[n] = 0;
            PUTS("\n");
            if (n) run_cmd(buf, cwd);
            n = 0;
            ureap(); uputs(cwd); PUTS("> ");
        } else if ((c == 127 || c == 8) && n > 0) {
            n--;
            PUTS("\b \b");
        } else if (n < 63 && c >= 32) {
            buf[n++] = c;
            sys(SYS_WRITE, (long)&buf[n - 1], 1);
        }
    }
}
/* ---------- программы ---------- */




/* Доказательство изоляции: одна и та же VA, у каждой задачи свои данные */

static UTEXT int deep(int n) {
    volatile char pad[512];
    pad[0] = n;
    return deep(n + 1) + pad[0];
}

