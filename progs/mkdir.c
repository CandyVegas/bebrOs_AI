#define USE_ARGV
#include "ulib.h"
#include "fs.h"
int prog_main(int argc, char **argv) {
    struct dir d;
    const char *leaf;
    int ln;
    if (argc != 2) { say("usage: mkdir path\n"); return 1; }
    if (!fs_ok()) { say("no myfs on disk\n"); return 1; }
    int r = split_path(argv[1], &d, &leaf, &ln);
    if (r < 0) { perr(r); return 1; }
    if (name_bad(leaf, ln)) { say("bad name (1-22 chars)\n"); return 1; }
    r = dir_has(&d, leaf, ln);
    if (r < 0) { perr(-3); return 1; }
    if (r) { say("already exists\n"); return 1; }
    unsigned s = alloc_sectors(1, 1);
    if (!s) { say("no space\n"); return 1; }
    unsigned char z[512];
    zero(z, 512);
    if (dwrite(s, z) < 0) { say("disk error\n"); return 1; }
    r = dir_add(&d, leaf, ln, 1, s, 512);
    if (r < 0) { aerr(r); return 1; }
    say("created directory "); say(argv[1]); say(", sector "); putnum(s); say("\n");
    return 0;
}
