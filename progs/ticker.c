#include "ulib.h"
int prog_main(long arg) {
    char c = arg ? (char)arg : 'T';
    for (int i = 0; i < 20; i++) { sys(SYS_WRITE, (long)&c, 1); sys(SYS_SLEEP, 20, 0); }
    say("\n");
    return 0;
}
