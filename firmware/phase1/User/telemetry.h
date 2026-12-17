#ifndef CIRCUIT_CHECK_TELEMETRY_H
#define CIRCUIT_CHECK_TELEMETRY_H

/* The HAL handle and UART IRQ belong to the original board support package.
 * This mode has exactly one TX producer. No modem or network is initialized. */
#include <stdint.h>
#include <stdio.h>
#include "fixture.h"
#include "probe_config.h"

#if PROBE_IS_LOCAL
#define TELEMETRY_VERSION "2.0-s2"
#else
#define TELEMETRY_VERSION "2.0-s1"
#endif
#ifdef CC_TUYA_CELL
#define TELEMETRY_CAPACITY 420U
#else
#define TELEMETRY_CAPACITY 288U
#endif

/* Optional debugger diagnostic. Sequence gaps are also visible to a receiver. */
static volatile uint32_t telemetry_dropped;

/* One bounded, interrupt-owned transmit buffer. Never mutate during a send.
 * If TX is still in progress, skip the new frame, not the next ADC burst. */
static void telemetry_send(uint32_t seq, uint32_t tick_ms,
                           uint16_t pa4_mv, uint16_t pa5_mv,
                           HAL_StatusTypeDef status, FixtureState state)
{
    static char line[TELEMETRY_CAPACITY];
    char values[56];
    const int valid = status == HAL_OK;
    const char *fields = "\"pa4_mv\":null,\"pa5_mv\":null,\"delta_mv\":null";
    if (g_uart1_handle.gState != HAL_UART_STATE_READY)
        goto dropped;

    if (valid)
    {
        int count = snprintf(values, sizeof(values),
                             "\"pa4_mv\":%u,\"pa5_mv\":%u,\"delta_mv\":%ld",
                             (unsigned)pa4_mv, (unsigned)pa5_mv,
                             (long)pa5_mv - (long)pa4_mv);
        if (count < 0 || (size_t)count >= sizeof(values))
            goto dropped;
        fields = values;
    }
    int n = snprintf(line, sizeof(line),
                     "{\"device_id\":\"cc-f407-01\",\"firmware_version\":\"" TELEMETRY_VERSION
                     "\",\"source\":\"REAL_ADC\",\"mode\":\"DUAL\","
                     "\"seq\":%lu,\"tick_ms\":%lu,\"vref_mv\":%u,%s,"
                     "\"valid\":%s,\"adc_status\":\"%s\",\"alarm\":\"%s\"}\r\n",
                     (unsigned long)seq, (unsigned long)tick_ms, (unsigned)PROBE_VREF_MV,
                     fields, valid ? "true" : "false",
                     valid ? "OK" : (status == HAL_TIMEOUT ? "TIMEOUT" : "ERROR"),
                     valid ? fixture_name(state) : "ADC_ERROR");
#ifdef CC_TUYA_CELL
    /* Only public diagnostics; never echo the config frame, modem or credentials. */
    if(n>=3 && (size_t)n<sizeof(line)) {
        n-=3; /* replace the closing brace and CR/LF */
        int k=snprintf(line+n,sizeof(line)-(size_t)n,
          ",\"cell_state\":%u,\"cell_failed_at\":%u,\"cell_tls_step\":%u,\"broker_seq\":%lu,\"broker_mv\":%u,\"broker_epoch\":%lu}\r\n",
          cell.stage,cell.failed_at,cell.cfg,(unsigned long)cell.ackseq,cell.ackmv,(unsigned long)cell.ackepoch);
        if(k<0 || (size_t)k>=sizeof(line)-(size_t)n) goto dropped;
        n+=k;
    }
#endif
    if (n > 0 && (size_t)n < sizeof(line) &&
        HAL_UART_Transmit_IT(&g_uart1_handle, (uint8_t *)line, (uint16_t)n) == HAL_OK)
        return;

dropped:
    ++telemetry_dropped;
}

#endif
