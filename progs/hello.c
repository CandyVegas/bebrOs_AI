#include "ulib.h"
int prog_main(long arg) {
    say("Hello from a program loaded from disk! arg = ");
    putnum(arg); say("\n");
    return 0;
}
