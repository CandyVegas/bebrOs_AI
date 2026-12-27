UFUNC void udisk(long sector) {
    char sec[512];
    char out[200];
    long t0 = sys(SYS_TICKS, 0, 0);
    long r = sys(SYS_DISKREAD, sector, (long)sec);     // блокируется до готовности
    long t1 = sys(SYS_TICKS, 0, 0);
    if (r < 0) { PUTS("disk read failed\n"); return; }
    int n = 0;
    for (int i = 0; i < 192 && sec[i]; i++) {
        char c = sec[i];
        out[n++] = (c == '\n' || (c >= 32 && c < 127)) ? c : '.';
    }
    PUTS("sector "); unum(sector); PUTS(": ");
    sys(SYS_WRITE, (long)out, n);
    PUTS("\n(read took "); unum(t1 - t0); PUTS(" ticks)\n");
}

