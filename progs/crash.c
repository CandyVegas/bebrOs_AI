#include "ulib.h"
int prog_main(long arg) {
    say("[crash] writing into my own code page...\n");
    *(volatile int *)0x80000000 = 1;            /* код отображён только для чтения */
    say("[crash] still alive?!\n");
    return 0;
}
