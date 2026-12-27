#include "ulib.h"
static int __attribute__((noinline)) rec(long d) {
    volatile char buf[256];
    buf[0] = (char)d;
    return rec(d + 1) + buf[0];
}
int prog_main(long arg) {
    say("[overflow] recursing until the guard page...\n");
    return rec(0);
}
