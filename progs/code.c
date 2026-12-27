#include "ulib.h"
int prog_main(long arg) {
    say("[code] returning "); putnum(arg); say("\n");
    return (int)arg;
}
