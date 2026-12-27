#include "ulib.h"
int prog_main(long n) {
    if (n <= 0) n = 3;
    for (long i = 1; i <= n; i++) {
        say("[count] "); putnum(i); say("/"); putnum(n); say("\n");
        sys(SYS_SLEEP, 100, 0);
    }
    return 0;
}
