#ifndef BLK_H
#define BLK_H
int  blk_init(void);                  /* >0: номер прерывания (INTID), <0: диска нет */
int  blk_ready(void);
unsigned long blk_capacity(void);     /* в секторах по 512 байт */
int  blk_start(unsigned long sector, int write); /* 0: чтение в буфер драйвера, 1: запись из него; не ждёт */
int  blk_irq(void);                   /* вызывать из IRQ; 1, если запрос завершён */
int  blk_status(void);                /* 0 = успех */
const unsigned char *blk_data(void);  /* 512 байт последнего чтения */
unsigned char *blk_buf(void);         /* тот же буфер, для заполнения перед записью */
#endif
