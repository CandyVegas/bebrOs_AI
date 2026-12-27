#include "ulib.h"
int prog_main(long arg) {
    say("[bad] writing to kernel memory 0x40000000...\n");
    *(volatile int *)0x40000000 = 1;
    say("[bad] still alive?!\n");
    return 0;
}
