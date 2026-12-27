#include "ulib.h"
static void w2(const char *s) { long n = 0; while (s[n]) n++; sys3(SYS_FDWRITE, 2, (long)s, n); }
static void n2(long v) {
    char b[24]; int i = 24;
    if (v < 0) { w2("-"); v = -v; }
    do { b[--i] = '0' + v % 10; v /= 10; } while (v);
    sys3(SYS_FDWRITE, 2, (long)(b + i), 24 - i);
}
static void show(const char *name, long r) { w2(name); w2(" = "); n2(r); w2("\n"); }
int prog_main(long arg) {
    char ok[3] = { 'o', 'k', '\n' };
    char buf[8];
    (void)arg;
    show("write fd1", sys3(SYS_FDWRITE, 1, (long)ok, 3));
    show("write fd7", sys3(SYS_FDWRITE, 7, (long)ok, 3));
    long d = sys(SYS_DUP, 1, 0);
    show("dup(1)", d);
    show("write dup", sys3(SYS_FDWRITE, d, (long)ok, 3));
    show("close dup", sys(SYS_CLOSE, d, 0));
    show("write closed", sys3(SYS_FDWRITE, d, (long)ok, 3));
    show("close again", sys(SYS_CLOSE, d, 0));
    show("close fd1", sys(SYS_CLOSE, 1, 0));
    show("old write after close", sys(SYS_WRITE, (long)ok, 3));
    w2("type a few keys: ");
    long r = sys3(SYS_READ, 0, (long)buf, 8);
    w2("\n");
    show("read", r);
    for (long i = 0; i < r; i++) show("byte", (unsigned char)buf[i]);
    return 0;
}
