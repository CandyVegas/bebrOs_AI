#include <stdint.h>

#define VGA_MEMORY ((volatile uint16_t*)0xB8000)

void kernel_main(void)
{
    const char* message = "Hello from 64-bit bebrOS!";

    for (int i = 0; message[i] != '\0'; i++)
    {
        VGA_MEMORY[i] = (uint16_t)message[i] | 0x0F00;
    }

    while (1)
    {
        __asm__ volatile ("hlt");
    }
}
