/* myfs в EL0: суперблок (сектор 0), корень (секторы 1-4, 64 записи по 32 байта), данные с сектора 5 */
UFUNC unsigned fs_rd32(const unsigned char *p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}
UFUNC void fs_wr32(unsigned char *p, unsigned v) {
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}
UFUNC int fs_read(long sector, unsigned char *buf)  { return sys(SYS_DISKREAD,  sector, (long)buf) < 0 ? -1 : 0; }
UFUNC int fs_write(long sector, unsigned char *buf) { return sys(SYS_DISKWRITE, sector, (long)buf) < 0 ? -1 : 0; }
UFUNC int fs_magic(const unsigned char *s) {
    return s[0] == 'M' && s[1] == 'Y' && s[2] == 'F' && s[3] == 'S';
}
/* длина слова (stop_space=1) или всей строки (0) */
UFUNC int fs_slen(const char *s, int stop_space) {
    const volatile char *p = s;
    int n = 0;
    while (p[n] && !(stop_space && p[n] == ' ')) n++;
    return n;
}
UFUNC int fs_nameeq(const unsigned char *e, const char *q, int qn) {
    if (qn <= 0 || qn >= 24) return 0;
    for (int i = 0; i < qn; i++) if (e[i] != (unsigned char)q[i]) return 0;
    return e[qn] == 0;
}
/* индекс файла, -1 = нет такого, -2 = нет ФС */
UFUNC int fs_find(const char *name, int qn, unsigned *start, unsigned *size) {
    unsigned char sec[512];
    if (fs_read(0, sec) < 0 || !fs_magic(sec)) return -2;
    unsigned n = fs_rd32(sec + 4);
    if (n > 64) n = 64;
    for (unsigned i = 0; i < n; i++) {
        if ((i % 16) == 0 && fs_read(1 + i / 16, sec) < 0) return -2;
        const unsigned char *e = sec + (i % 16) * 32;
        if (fs_nameeq(e, name, qn)) { *start = fs_rd32(e + 24); *size = fs_rd32(e + 28); return (int)i; }
    }
    return -1;
}




