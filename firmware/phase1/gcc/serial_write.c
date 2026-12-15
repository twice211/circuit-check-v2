#include "stm32f4xx.h"

int _write(int fd, char *data, int length)
{
    int index;
    (void)fd;
    for (index = 0; index < length; index++)
    {
        while (!(USART1->SR & USART_SR_TXE)) {}
        USART1->DR = (unsigned char)data[index];
    }
    return length;
}
