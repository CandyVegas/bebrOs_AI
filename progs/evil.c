#include "ulib.h"
int prog_main(long arg) {
    long r = sys(SYS_WRITE, 0x80001000, 16);    /* за пределами моего образа (1 страница) */
    say(r < 0 ? "[evil] pointer beyond my image: denied\n" : "[evil] ACCEPTED - kernel bug!\n");
    return 0;
}
