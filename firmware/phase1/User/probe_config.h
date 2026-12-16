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

/* 0 preserves the original text/CSV formats. Modes 6 and 9 emit NDJSON.
 * In a single-channel build the idle channel is never selected or converted. */
#define PROBE_DIAG_DUAL     1
#define PROBE_DIAG_PA5_ONLY 2
#define PROBE_DIAG_PA4_ONLY 3
#define PROBE_DIAG_FIXTURE  4
#define PROBE_DIAG_TELEMETRY  6
#define PROBE_DIAG_KEYMENU    8
#define PROBE_DIAG_LOCAL      9
#define PROBE_DIAG_LOCAL_TOUCH 13
#ifndef PROBE_DIAG_MODE
#define PROBE_DIAG_MODE 0
#endif

#if PROBE_VREF_MV < 1800U || PROBE_VREF_MV > 3600U
#error Unsupported VREF+ configuration
#endif
#if PROBE_SAMPLES != 10U && PROBE_SAMPLES != 32U
#error Use 10 or 32 averaged conversions
#endif
#define PROBE_IS_LOCAL_TOUCH (PROBE_DIAG_MODE == PROBE_DIAG_LOCAL_TOUCH)
#define PROBE_IS_LOCAL (PROBE_DIAG_MODE == PROBE_DIAG_LOCAL || PROBE_IS_LOCAL_TOUCH)
#if PROBE_IS_LOCAL_TOUCH && !defined(CC_LOCAL_STOCK5510_GT911_5D)
#error Local touch requires the explicit stock 5510 / GT911 0x5D profile
#endif
#define PROBE_HAS_TELEMETRY (PROBE_IS_LOCAL || PROBE_DIAG_MODE == PROBE_DIAG_TELEMETRY)
#define PROBE_HAS_FIXTURE (PROBE_HAS_TELEMETRY || PROBE_DIAG_MODE == PROBE_DIAG_FIXTURE)

#if PROBE_DIAG_MODE < 0 || (PROBE_DIAG_MODE > PROBE_DIAG_FIXTURE && !PROBE_HAS_TELEMETRY && PROBE_DIAG_MODE != PROBE_DIAG_KEYMENU)
#error Use 0 (normal), 1 (diagnostic dual), 2 (PA5 only), 3 (PA4 only), 4 (fixture), 6 (telemetry), 8 (keymenu), 9 (local) or 13 (local touch)
#endif
#if PROBE_HAS_TELEMETRY && PROBE_CSV
#error Telemetry uses NDJSON, not CSV
#endif

#endif
