#include "ulib.h"
int prog_main(long arg) {
    char buf[1000];
    for (int i = 0; i < 1000; i++) buf[i] = 'A' + (i % 26);
    long r = sys(SYS_WRITE, (long)buf, 1000);
    say("\nreturned "); putnum(r); say("\n");
    return 0;
}
