#define USE_ARGV
#include "ulib.h"
static void show(const char *name, long v) { say(name); say(" = "); putnum(v); say("\n"); }
int prog_main(int argc, char **argv) {
    char buf[256];
    long total = 0, n;
    if (argc < 2 || argc > 3) { say("usage: fdcat path [keep]\n"); return 1; }
    long fd = sys(SYS_OPEN, (long)argv[1], 0);
    show("open", fd);
    if (fd < 0) return 1;
    for (;;) {
        n = sys3(SYS_READ, fd, (long)buf, sizeof buf);
        if (n < 0) { show("read error", n); break; }
        if (n == 0) break;
        sys(SYS_WRITE, (long)buf, n);
        total += n;
    }
    say("\n");
    show("bytes", total);
    show("read at eof", sys3(SYS_READ, fd, (long)buf, sizeof buf));
    if (argc == 3) { say("left open\n"); return 0; }   /* файл должно закрыть ядро */
    show("close", sys(SYS_CLOSE, fd, 0));
    show("close again", sys(SYS_CLOSE, fd, 0));
    return 0;
}
