#include "ulib.h"
int prog_main(long arg) {
    volatile long v = arg;
    say("[iso] my variable is at "); puthex((unsigned long)&v); say("\n");
    for (int i = 0; i < 4; i++) {
        say("[iso] it holds "); putnum(v); say("\n");
        sys(SYS_SLEEP, 100, 0);
    }
    return 0;
}
