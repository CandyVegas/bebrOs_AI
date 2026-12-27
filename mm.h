#ifndef MM_H
#define MM_H

#define PAGE_SIZE        4096UL
#define USER_BASE        0x80000000UL
#define USER_STACK_TOP   0x80100000UL
#define USER_STACK_PAGES 2

void *alloc_page(void);
void  free_page(void *p);

unsigned long *as_kernel(void);                 // таблица ядра (idle)
unsigned long *as_new(void);                    // новое пространство (общая часть ядра)
int   as_map(unsigned long *as, unsigned long va, unsigned long pa, int rw);
void  as_free(unsigned long *as);               // освобождает таблицы и все страницы
void  as_switch(unsigned long *as);
void  sync_icache(void *p, unsigned long n);

#endif
