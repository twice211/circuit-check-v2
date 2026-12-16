#ifndef CIRCUIT_CHECK_ACQUISITION_CONFIG_H
#define CIRCUIT_CHECK_ACQUISITION_CONFIG_H

/* Set to measured VREF+ in mV, never the voltage of a test node. */
#ifndef PROBE_VREF_MV
#define PROBE_VREF_MV 3300U
#endif
#ifndef PROBE_SAMPLES
#define PROBE_SAMPLES 10U
#endif
#ifndef PROBE_CSV
#define PROBE_CSV 0
#endif

/* 0 preserves the original text/CSV formats. Mode 6 emits NDJSON.
 * In a single-channel build the idle channel is never selected or converted. */
#define PROBE_DIAG_DUAL     1
#define PROBE_DIAG_PA5_ONLY 2
#define PROBE_DIAG_PA4_ONLY 3
#define PROBE_DIAG_FIXTURE  4
#define PROBE_DIAG_TELEMETRY  6
#ifndef PROBE_DIAG_MODE
#define PROBE_DIAG_MODE 0
#endif

#if PROBE_VREF_MV < 1800U || PROBE_VREF_MV > 3600U
#error Unsupported VREF+ configuration
#endif
#if PROBE_SAMPLES != 10U && PROBE_SAMPLES != 32U
#error Use 10 or 32 averaged conversions
#endif
#define PROBE_HAS_FIXTURE (PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE || PROBE_DIAG_MODE == PROBE_DIAG_TELEMETRY)

#if PROBE_DIAG_MODE < 0 || (PROBE_DIAG_MODE > PROBE_DIAG_FIXTURE && PROBE_DIAG_MODE != PROBE_DIAG_TELEMETRY)
#error Use 0 (normal), 1 (diagnostic dual), 2 (PA5 only), 3 (PA4 only), 4 (fixture) or 6 (telemetry)
#endif
#if PROBE_DIAG_MODE == PROBE_DIAG_TELEMETRY && PROBE_CSV
#error Telemetry uses NDJSON, not CSV
#endif

#endif
