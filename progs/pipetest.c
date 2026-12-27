#include "ulib.h"
static void show(const char *name, long v) { say(name); say(" = "); putnum(v); say("\n"); }
int prog_main(long arg) {
    int f[2], g[2];
    char buf[16], big[256];
    (void)arg;
    show("pipe", sys(SYS_PIPE, (long)f, 0));
    show("fds", f[0] * 10 + f[1]);
    show("write", sys3(SYS_FDWRITE, f[1], (long)"hello", 5));
    show("write to read end", sys3(SYS_FDWRITE, f[0], (long)"x", 1));
    show("read from write end", sys3(SYS_READ, f[1], (long)buf, 16));
    long r = sys3(SYS_READ, f[0], (long)buf, 16);
    show("read", r);
    say("data: "); if (r > 0) sys(SYS_WRITE, (long)buf, r); say("\n");
    show("dup2", sys(SYS_DUP2, f[1], 6));
    show("close write", sys(SYS_CLOSE, f[1], 0));
    show("write via dup", sys3(SYS_FDWRITE, 6, (long)"world", 5));
    show("close dup", sys(SYS_CLOSE, 6, 0));
    show("read rest", sys3(SYS_READ, f[0], (long)buf, 16));
    show("read eof", sys3(SYS_READ, f[0], (long)buf, 16));
    sys(SYS_CLOSE, f[0], 0);
    sys(SYS_PIPE, (long)g, 0);
    sys(SYS_CLOSE, g[0], 0);
    show("write no reader", sys3(SYS_FDWRITE, g[1], (long)"x", 1));
    sys(SYS_CLOSE, g[1], 0);
    long bad = 0;
    for (int i = 0; i < 20; i++) {
        if (sys(SYS_PIPE, (long)f, 0) < 0) { bad++; continue; }
        sys(SYS_CLOSE, f[0], 0); sys(SYS_CLOSE, f[1], 0);
    }
    show("pipe failures", bad);
    for (int i = 0; i < 256; i++) big[i] = 'A' + i % 26;
    sys(SYS_PIPE, (long)f, 0);
    show("fill 1", sys3(SYS_FDWRITE, f[1], (long)big, 256));
    show("fill 2", sys3(SYS_FDWRITE, f[1], (long)big, 256));
    show("read 16", sys3(SYS_READ, f[0], (long)buf, 16));
    return 0;          /* канал остаётся открытым: его должно закрыть ядро */
}
