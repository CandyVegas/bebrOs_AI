#define USE_ARGV
#include "ulib.h"
int prog_main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        say(argv[i]);
        if (i + 1 < argc) say(" ");
    }
    say("\n");
    return 0;
}
