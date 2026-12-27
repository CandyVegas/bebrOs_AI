#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define SECTOR   512
#define NSECT    32768
#define DIR_SECT 4
#define DATA_START (1 + DIR_SECT)
#define MAXFILES (DIR_SECT * SECTOR / 32)

static void le32(uint8_t *p, uint32_t v) {
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s disk.img file...\n", argv[0]); return 1; }
    int nfiles = argc - 2;
    if (nfiles > MAXFILES) { fprintf(stderr, "too many files (max %d)\n", MAXFILES); return 1; }

    uint8_t *img = calloc(NSECT, SECTOR);
    if (!img) return 1;
    uint32_t next = DATA_START;

    for (int i = 0; i < nfiles; i++) {
        const char *path = argv[i + 2];
        const char *name = strrchr(path, '/');
        name = name ? name + 1 : path;
        if (strlen(name) >= 24) { fprintf(stderr, "name too long: %s\n", name); return 1; }

        FILE *f = fopen(path, "rb");
        if (!f) { perror(path); return 1; }
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint32_t secs = (size + SECTOR - 1) / SECTOR;
        if (next + secs > NSECT) { fprintf(stderr, "disk full\n"); return 1; }
        if (fread(img + (size_t)next * SECTOR, 1, size, f) != (size_t)size) { perror("read"); return 1; }
        fclose(f);

        uint8_t *e = img + SECTOR + i * 32;
        strncpy((char *)e, name, 23);
        le32(e + 24, next);
        le32(e + 28, size);
        printf("%-16s sector %5u  %6ld bytes\n", name, next, size);
        next += secs;
    }

    memcpy(img, "MYFS", 4);
    le32(img + 4, nfiles);
    le32(img + 8, DIR_SECT);
    le32(img + 12, DATA_START);

    FILE *o = fopen(argv[1], "wb");
    if (!o) { perror(argv[1]); return 1; }
    fwrite(img, SECTOR, NSECT, o);
    fclose(o);
    printf("wrote %s (%d files)\n", argv[1], nfiles);
    return 0;
}
