#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LED/led.h"
#include <stdio.h>
#include <string.h>

static UART_HandleTypeDef modem_uart;

static char reply[2048];

static int receive_until(const char *expected, uint32_t timeout)
{
    uint32_t start = HAL_GetTick();
    size_t count = 0;
    size_t line_start = 0;
    size_t expected_length = strlen(expected);
    int opening = strcmp(expected, "+QIOPEN: 0,0\r\n") == 0;
    uint8_t byte;

    reply[0] = '\0';
    while (HAL_GetTick() - start < timeout && count < sizeof(reply) - 1)
    {
        if (HAL_UART_Receive(&modem_uart, &byte, 1, 20) != HAL_OK)
            continue;
        reply[count++] = (char)byte;
        reply[count] = '\0';
        if (byte == (uint8_t)expected[expected_length - 1] &&
            count >= expected_length &&
            memcmp(reply + count - expected_length, expected, expected_length) == 0)
            return 1;
        if (byte == '\n')
        {
            const char *line = reply + line_start;
            if (strcmp(line, "ERROR\r\n") == 0 ||
                strcmp(line, "SEND FAIL\r\n") == 0 ||
                (opening && strncmp(line, "+QIOPEN:", 8) == 0))
                return 0;
            line_start = count;
        }
    }
    return 0;
}
static int send_and_wait(const char *data, const char *expected, uint32_t timeout)
{
    int success;
    int is_command = strncmp(data, "AT", 2) == 0;
    if (is_command)
        printf(">> %s\n", data);
    else
        puts(">> HTTP POST");

    success = HAL_UART_Transmit(&modem_uart, (uint8_t *)data,
                               (uint16_t)strlen(data), 1000) == HAL_OK &&
              receive_until(expected, timeout);
    if (strncmp(data, "AT+QIRD=", 8) != 0)
        puts(reply[0] ? reply : "(no response)");
    puts(success ? "STEP OK" : "STEP FAILED");
    return success;
}
static int upload(void)
{
    static const char body[] =
        "{\"test_id\":\"f407-auto-test\",\"simulated\":true,\"voltage_mv\":3300}";
    char request[256];
    char command[32];
    int size;
    int success = 0;
    unsigned int attempt;

    for (attempt = 0; attempt < 20; attempt++)
    {
        if (send_and_wait("AT+CGATT?\r", "\r\nOK\r\n", 2000) &&
            strstr(reply, "+CGATT: 1"))
            break;
        delay_ms(1000);
    }
    if (attempt == 20)
        return 0;

    if (!send_and_wait("AT+QIACT?\r", "\r\nOK\r\n", 3000))
        return 0;
    if (!strstr(reply, "+QIACT: 1,1,") &&
        !send_and_wait("AT+QIACT=1\r", "\r\nOK\r\n", 155000))
        return 0;

    send_and_wait("AT+QICLOSE=0\r", "\r\nOK\r\n", 12000);
    if (!send_and_wait("AT+QIOPEN=1,0,\"TCP\",\"httpbin.org\",80,0,0\r",
                       "+QIOPEN: 0,0\r\n", 150000))
        return 0;

    size = sprintf(request,
                   "POST /post HTTP/1.1\r\nHost: httpbin.org\r\n"
                   "Content-Type: application/json\r\nContent-Length: %u\r\n"
                   "Connection: close\r\n\r\n%s",
                   (unsigned int)(sizeof(body) - 1), body);
    sprintf(command, "AT+QISEND=0,%d\r", size);

    if (send_and_wait(command, ">", 5000) &&
        send_and_wait(request, "+QIURC: \"recv\",0\r\n", 30000) &&
        send_and_wait("AT+QIRD=0,1500\r", "\r\nOK\r\n", 10000))
    {
        success = strstr(reply, "HTTP/1.1 200") &&
                  strstr(reply, "\"test_id\": \"f407-auto-test\"") &&
                  strstr(reply, "\"simulated\": true") &&
                  strstr(reply, "\"voltage_mv\": 3300");
    }
    puts(reply);
    send_and_wait("AT+QICLOSE=0\r", "\r\nOK\r\n", 10000);
    return success;
}

int main(void)
{
    GPIO_InitTypeDef pins = {0};
    HAL_Init();
    sys_stm32_clock_init(336, 8, 2, 7);
    delay_init(168);
    led_init();
    usart_init(115200);
    LED0(1);
    LED1(1);

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART2_CLK_ENABLE();
    pins.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    pins.Mode = GPIO_MODE_AF_PP;
    pins.Pull = GPIO_PULLUP;
    pins.Speed = GPIO_SPEED_FREQ_HIGH;
    pins.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &pins);

    modem_uart.Instance = USART2;
    modem_uart.Init.BaudRate = 115200;
    modem_uart.Init.WordLength = UART_WORDLENGTH_8B;
    modem_uart.Init.StopBits = UART_STOPBITS_1;
    modem_uart.Init.Parity = UART_PARITY_NONE;
    modem_uart.Init.Mode = UART_MODE_TX_RX;
    modem_uart.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    modem_uart.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&modem_uart) != HAL_OK)
    {
        LED0(0);
        printf("USART2 init failed\r\n");
        for (;;) {}
    }

    puts("F407 autonomous upload starting");
    if (upload())
    {
        LED1(0);
        puts("UPLOAD VERIFIED: HTTP 200 and simulated data matched");
    }
    else
    {
        LED0(0);
        puts("UPLOAD NOT VERIFIED");
    }
    for (;;) {}
}
