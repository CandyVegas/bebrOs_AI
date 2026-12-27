enum { SYS_WRITE = 1, SYS_EXIT, SYS_TICKS, SYS_SLEEP, SYS_YIELD, SYS_GETC, SYS_SPAWN, SYS_INFO, SYS_DISKREAD, SYS_DISKWRITE, SYS_XBEGIN, SYS_XPUT, SYS_XGO, SYS_KILL, SYS_XARGS, SYS_READ, SYS_FDWRITE, SYS_CLOSE, SYS_DUP, SYS_PIPE, SYS_DUP2, SYS_XFD, SYS_ISATTY, SYS_OPEN, SYS_FORK, SYS_WAIT, SYS_XEXEC };
static inline __attribute__((always_inline))
long sys(long n, long a, long b) {
    register long x8 asm("x8") = n;
    register long x0 asm("x0") = a;
    register long x1 asm("x1") = b;
    asm volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1) : "memory");
    return x0;
}
static void say(const char *s) {
    long n = 0;
    while (s[n]) n++;
    while (n > 0) { long c = n > 200 ? 200 : n; sys(SYS_WRITE, (long)s, c); s += c; n -= c; }
}
static void putnum(long v) {
    char b[24]; int i = 24;
    if (v < 0) { say("-"); v = -v; }
    do { b[--i] = '0' + v % 10; v /= 10; } while (v);
    sys(SYS_WRITE, (long)(b + i), 24 - i);
}
static void puthex(unsigned long v) {
    char b[16]; int i = 16;
    do { b[--i] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v);
    say("0x"); sys(SYS_WRITE, (long)(b + i), 16 - i);
}

/* Программа определяет либо int prog_main(long arg)          - число или буква из argv[1],
   либо (с #define USE_ARGV до #include) int prog_main(int argc, char **argv) */
#ifdef USE_ARGV
int prog_main(int argc, char **argv);
#else
int prog_main(long arg);
#endif
void __attribute__((section(".text.start"), noreturn)) _start(long argc, char **argv) {
#ifdef USE_ARGV
    long r = prog_main((int)argc, argv);
#else
    long a = 0;
    if (argc > 1) {
        const char *s = argv[1];
        if (*s >= '0' && *s <= '9') { while (*s >= '0' && *s <= '9') a = a * 10 + (*s++ - '0'); }
        else a = *s;
    }
    long r = prog_main(a);
#endif
    sys(SYS_EXIT, r, 0);
    for (;;) ;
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
static long fork(void) { return sys(SYS_FORK, 0, 0); }
static long wait(long pid) { return sys(SYS_WAIT, pid, 0); }
