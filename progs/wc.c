#include "ulib.h"
int prog_main(long arg) {
    long lines = 0, words = 0, chars = 0;
    int inw = 0, done = 0;
    int tty = sys(SYS_ISATTY, 0, 0) == 1;
    char buf[128];
    (void)arg;
    if (tty) say("type text, Ctrl+D = finish, Ctrl+C = abort\n");
    while (!done) {
        long n = sys3(SYS_READ, 0, (long)buf, sizeof buf);
        if (n <= 0) break;
        for (long i = 0; i < n; i++) {
            char c = buf[i];
            if (tty && c == 4) { done = 1; break; }
            if (c == '\r') c = '\n';
            if (tty) sys(SYS_WRITE, (long)&c, 1);
            chars++;
            if (c == '\n') lines++;
            if (c == ' ' || c == '\n' || c == '\t') inw = 0;
            else if (!inw) { inw = 1; words++; }
        }
    }
    say("lines "); putnum(lines);
    say(", words "); putnum(words);
    say(", chars "); putnum(chars);
    say("\n");
    return 0;
}
