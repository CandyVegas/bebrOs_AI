#define USE_ARGV
#include "ulib.h"
#include "fs.h"
int prog_main(int argc, char **argv) {
    unsigned char buf[ROOT_N * 512];
    struct dir d;
    if (!fs_ok()) { say("no myfs on disk\n"); return 1; }
    int r = open_dir(argc > 1 ? argv[1] : "", &d);
    if (r < 0) { perr(r); return 1; }
    if (dir_load(&d, buf) < 0) { perr(-3); return 1; }
    int cnt = 0;
    for (unsigned i = 0; i < 16 * d.n; i++) {
        const unsigned char *e = buf + i * 32;
        if (e[0] == 0) continue;
        int l = 0;
        while (e[l]) l++;
        say((const char *)e);
        if (e[23] == 1) { say("/"); l++; }
        do { say(" "); l++; } while (l < 16);
        if (e[23] == 1) { say("dir, sector "); putnum(rd32(e + 24)); }
        else { putnum(rd32(e + 28)); say(" bytes, sector "); putnum(rd32(e + 24)); }
        say("\n");
        cnt++;
    }
    putnum(cnt); say(" entries\n");
    return 0;
}
