#define USE_ARGV
#include "ulib.h"
static void show(const char *name, long v) { say(name); say(" = "); putnum(v); say("\n"); }
static char pat(long i) { return (i % 50 == 49) ? '\n' : (char)('a' + i % 26); }
int prog_main(int argc, char **argv) {
    char buf[256];
    long n = 0, done = 0, pos = 0, bad = -1;
    int fd;
    if (argc < 3) { say("usage: fdput path n [keep|two]\n"); return 1; }
    for (const char *s = argv[2]; *s >= '0' && *s <= '9'; s++) n = n * 10 + (*s - '0');
    fd = (int)sys(SYS_OPEN, (long)argv[1], (argc >= 5 && argv[4][0] == 111) ? 2 : (argc >= 5 && argv[4][0] == 97) ? 3 : 1);
    show("open", fd);
    if (fd < 0) return 1;
    if (argc >= 4 && argv[3][0] == 't') show("second open", sys(SYS_OPEN, (long)argv[1], 1));
    show("probe", sys3(SYS_FDWRITE, fd, (long)buf, 0));
    while (done < n) {
        long k = n - done, r;
        if (k > 256) k = 256;
        for (long i = 0; i < k; i++) buf[i] = pat(done + i);
        r = sys3(SYS_FDWRITE, fd, (long)buf, k);
        if (r != k) { show("write error", r); break; }
        done += r;
    }
    show("written", done);
    if (argc >= 4 && argv[3][0] == 'k') { say("left open\n"); return 0; }
    show("close", sys(SYS_CLOSE, fd, 0));
    show("close again", sys(SYS_CLOSE, fd, 0));
    fd = (int)sys(SYS_OPEN, (long)argv[1], 0);
    while (fd >= 0) {
        long r = sys3(SYS_READ, fd, (long)buf, 256);
        if (r <= 0) break;
        for (long i = 0; i < r && bad < 0; i++) if (buf[i] != pat(pos + i)) bad = pos + i;
        pos += r;
    }
    show("read back", pos);
    show("first mismatch", bad);
    if (fd >= 0) sys(SYS_CLOSE, fd, 0);
    return 0;
}
