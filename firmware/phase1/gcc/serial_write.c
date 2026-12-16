#include "stm32f4xx.h"
#include "../User/probe_config.h"

int _write(int fd, char *data, int length)
{
    (void)fd;
#if PROBE_DIAG_MODE == PROBE_DIAG_TELEMETRY
    /* Suppress the stock LCD driver's boot printf and any incidental stdio.
     * This mode owns USART1 exclusively via HAL_UART_Transmit_IT. */
    (void)data;
#else
    int index;
    for (index = 0; index < length; index++)
    {
        while (!(USART1->SR & USART_SR_TXE)) {}
        USART1->DR = (unsigned char)data[index];
    }
#endif
    return length;
}
