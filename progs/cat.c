#define USE_ARGV
#include "ulib.h"
#include "fs.h"
int prog_main(int argc, char **argv) {
    unsigned char buf[512];
    unsigned start, size;
    int type;
    if (argc == 1) {
        char b[128];
        for (;;) {
            long n = sys3(SYS_READ, 0, (long)b, sizeof b);
            if (n <= 0) break;
            if (sys(SYS_WRITE, (long)b, n) < 0) break;
        }
        return 0;
    }
    if (argc != 2) { say("usage: cat path\n"); return 1; }
    if (!fs_ok()) { say("no myfs on disk\n"); return 1; }
    int r = lookup(argv[1], &start, &size, &type);
    if (r < 0) { perr(r); return 1; }
    if (type == 1) { say("is a directory\n"); return 1; }
    for (unsigned off = 0; off < size; off += 512) {
        if (dread(start + off / 512, buf) < 0) { say("read error\n"); return 1; }
        unsigned len = size - off < 512 ? size - off : 512;
        for (unsigned o = 0; o < len; o += 128) {
            unsigned c = len - o < 128 ? len - o : 128;
            sys(SYS_WRITE, (long)(buf + o), c);
        }
    }
    return 0;
}
