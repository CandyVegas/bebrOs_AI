#define USE_ARGV
#include "ulib.h"

static void num(const char *l, long v) { say(l); putnum(v); say("\n"); }
static long rd(long fd, char *b, long n) { return sys3(SYS_READ, fd, (long)b, n); }

/* forktest x /prog [args]: fork, потомок грузит /prog и делает XEXEC */
static int exec_test(int argc, char **argv) {
    if (argc < 3) { say("usage: forktest x /prog [args]\n"); return 1; }
    long pid = fork();
    if (pid < 0) { say("fork failed\n"); return 1; }
    if (pid > 0) {
        long r = wait(pid);
        num("parent: child code = ", r >> 16);
        return 0;
    }
    char buf[512], a[200];
    long size = 0, n, fd = sys(SYS_OPEN, (long)argv[2], 0);
    if (fd >= 0) {
        while ((n = rd(fd, buf, 256)) > 0) size += n;
        sys(SYS_CLOSE, fd, 0);
    }
    num("child: size = ", size);
    if (size > 0 && sys(SYS_XBEGIN, size, 0) == 0) {
        fd = sys(SYS_OPEN, (long)argv[2], 0);
        for (long off = 0; off < size; off += 512) {
            long got = 0;
            while (got < 512) {
                n = rd(fd, buf + got, 512 - got > 256 ? 256 : 512 - got);
                if (n <= 0) break;
                got += n;
            }
            for (long i = got; i < 512; i++) buf[i] = 0;
            if (sys(SYS_XPUT, off, (long)buf) < 0) { say("xput failed\n"); return 3; }
        }
        sys(SYS_CLOSE, fd, 0);
        long al = 0;
        const char *p = argv[2];
        if (*p == '/') p++;
        while (*p && al < 100) a[al++] = *p++;
        for (int i = 3; i < argc; i++) {
            if (al >= 180) break;
            a[al++] = ' ';
            for (p = argv[i]; *p && al < 190; p++) a[al++] = *p;
        }
        a[al] = 0;
        sys(SYS_XARGS, (long)a, al);
    }
    sys(SYS_XEXEC, 0, 0);
    say("xexec failed (old image kept)\n");
    return 2;
}

int prog_main(int argc, char **argv) {
    long r, pid;
    if (argc > 1 && argv[1][0] == 'x') return exec_test(argc, argv);
    if (argc > 1 && argv[1][0] == 'o') {           /* сирота: родитель выходит первым */
        pid = fork();
        if (pid < 0) { say("fork failed\n"); return 1; }
        if (pid == 0) { sys(SYS_SLEEP, 30, 0); say("orphan child: parent is gone\n"); return 5; }
        say("parent exits first\n");
        return 0;
    }
    volatile int x = 1;
    pid = fork();
    if (pid < 0) { say("fork failed\n"); return 1; }
    if (pid == 0) { x = 99; say("child: x = 99\n"); return 7; }
    r = wait(-1);
    num("1: pid match = ", (r & 0xffff) == pid);
    num("1: code = ", r >> 16);
    num("1: x in parent = ", x);
    num("1: wait again = ", wait(-1));

    pid = fork();
    if (pid == 0) return 3;
    sys(SYS_SLEEP, 20, 0);
    say("2: ps with zombie:\n");
    sys(SYS_INFO, 1, 0);
    r = wait(pid);
    num("2: code = ", r >> 16);
    say("2: ps after wait:\n");
    sys(SYS_INFO, 1, 0);

    pid = fork();
    if (pid == 0) { for (;;) ; }
    sys(SYS_KILL, pid, 0);
    r = wait(pid);
    num("3: killed code = ", r >> 16);

    pid = fork();
    if (pid == 0) { *(volatile int *)0 = 1; return 0; }
    r = wait(pid);
    num("4: fault code = ", r >> 16);

    for (int i = 0; i < 3; i++) { pid = fork(); if (pid == 0) return 10 + i; }
    long sum = 0;
    for (int i = 0; i < 3; i++) { r = wait(-1); sum += r >> 16; }
    num("5: sum of codes = ", sum);
    num("5: wait = ", wait(-1));

    int made = 0;
    for (int i = 0; i < 10; i++) {
        pid = fork();
        if (pid == 0) { sys(SYS_SLEEP, 20, 0); return 1; }
        if (pid < 0) break;
        made++;
    }
    num("6: children made = ", made);
    while (wait(-1) > 0) ;
    num("6: wait = ", wait(-1));
    say("forktest done\n");
    return 0;
}
