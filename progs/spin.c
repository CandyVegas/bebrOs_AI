#include "ulib.h"
int prog_main(long arg) {
    volatile long i = 0;
    say("[spin] looping forever; press Ctrl+C or use kill N\n");
    for (;;) i++;
}
