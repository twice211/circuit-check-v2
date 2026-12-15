#ifndef CIRCUIT_CHECK_ACQUISITION_CONFIG_H
#define CIRCUIT_CHECK_ACQUISITION_CONFIG_H

/* Set to measured VREF+ in mV, never the voltage of a test node. */
#define PROBE_VREF_MV 3300U
#define PROBE_SAMPLES 10U
#define PROBE_CSV 0

#if PROBE_VREF_MV < 1800U || PROBE_VREF_MV > 3600U
#error Unsupported VREF+ configuration
#endif
#if PROBE_SAMPLES != 10U && PROBE_SAMPLES != 32U
#error Use 10 or 32 averaged conversions
#endif

#endif
