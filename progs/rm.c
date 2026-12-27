#define USE_ARGV
#include "ulib.h"
#include "fs.h"
int prog_main(int argc, char **argv) {
    unsigned char buf[ROOT_N * 512], sub[512];
    struct dir d;
    const char *leaf;
    int ln;
    if (argc != 2) { say("usage: rm path\n"); return 1; }
    if (!fs_ok()) { say("no myfs on disk\n"); return 1; }
    int r = split_path(argv[1], &d, &leaf, &ln);
    if (r < 0) { perr(r); return 1; }
    if (dir_load(&d, buf) < 0) { perr(-3); return 1; }
    int i = dir_find(&d, buf, leaf, ln);
    if (i < 0) { say("not found\n"); return 1; }
    unsigned char *e = buf + i * 32;
    if (e[23] == 1) {
        if (dread(rd32(e + 24), sub) < 0) { perr(-3); return 1; }
        for (int j = 0; j < 16; j++)
            if (sub[j * 32] != 0) { say("directory not empty\n"); return 1; }
    }
    zero(e, 32);
    if (dwrite(d.sec + i / 16, buf + (i / 16) * 512) < 0) { perr(-3); return 1; }
    say("removed\n");
    return 0;
}
