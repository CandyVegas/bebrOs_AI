#define USE_ARGV
#include "ulib.h"
#include "fs.h"
int prog_main(int argc, char **argv) {
    unsigned char buf[512];
    struct dir sd, dd;
    const char *sleaf, *dleaf;
    int sl, dl, st, dt;
    unsigned sstart, ssize, ds, dz;
    if (argc != 3) { say("usage: cp src dst\n"); return 1; }
    if (!fs_ok()) { say("no myfs on disk\n"); return 1; }
    int r = lookup(argv[1], &sstart, &ssize, &st);
    if (r < 0) { perr(r); return 1; }
    if (st == 1) { say("is a directory\n"); return 1; }
    r = split_path(argv[1], &sd, &sleaf, &sl);
    if (r < 0) { perr(r); return 1; }
    if (lookup(argv[2], &ds, &dz, &dt) == 0) {
        if (dt != 1) { say("already exists\n"); return 1; }
        dd.sec = ds; dd.n = 1; dleaf = sleaf; dl = sl;
    } else {
        r = split_path(argv[2], &dd, &dleaf, &dl);
        if (r < 0) { perr(r); return 1; }
    }
    if (name_bad(dleaf, dl)) { say("bad name (1-22 chars)\n"); return 1; }
    r = dir_has(&dd, dleaf, dl);
    if (r < 0) { perr(-3); return 1; }
    if (r) { say("already exists\n"); return 1; }
    unsigned secs = (ssize + 511) / 512;
    unsigned s = alloc_sectors(secs ? secs : 1, 0);
    if (!s) { say("no space\n"); return 1; }
    for (unsigned k = 0; k < secs; k++) {
        if (dread(sstart + k, buf) < 0) { say("read error\n"); return 1; }
        if (dwrite(s + k, buf) < 0) { say("write failed (disk full?)\n"); return 1; }
    }
    r = dir_add(&dd, dleaf, dl, 0, s, ssize);
    if (r < 0) { aerr(r); return 1; }
    say("copied "); say(argv[1]); say(" -> "); say(argv[2]); say(": ");
    putnum(ssize); say(" bytes, "); putnum(secs); say(" sector(s), from sector "); putnum(s); say("\n");
    return 0;
}
