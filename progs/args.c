#define USE_ARGV
#include "ulib.h"
int prog_main(int argc, char **argv) {
    say("argc = "); putnum(argc); say("\n");
    for (int i = 0; i < argc; i++) {
        say("argv["); putnum(i); say("] = \""); say(argv[i]); say("\"\n");
    }
    say("argv array at "); puthex((unsigned long)argv); say("\n");
    return argc;
}
