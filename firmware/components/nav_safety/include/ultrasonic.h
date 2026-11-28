/* SPDX-License-Identifier: Apache-2.0 */
/*
 * HC-SR04 / HC-SR04P driver: 10 us TRIG pulse, ECHO width measured by MCPWM
 * hardware capture (no busy-wait). Pins and calibration come from Kconfig
 * (NAV_US_TRIG_GPIO / NAV_US_ECHO_GPIO / NAV_US_CAL_OFFSET_CM).
 *
 * 3.3 V ONLY: a 5 V HC-SR04 ECHO needs a 1k/2k divider before the GPIO (CONTRACTS §1.3).
 */
#ifndef NAV_ULTRASONIC_H_
#define NAV_ULTRASONIC_H_

#include <stdint.h>

int ultrasonic_init(void);

/* One raw measurement in cm, or -1 (no echo / timeout / not initialized).
 * Blocks <= ~30 ms. Call from a single task, at least 50 ms apart
 * (the sensor needs the gap to settle). */
int32_t ultrasonic_measure_cm(void);

#endif /* NAV_ULTRASONIC_H_ */
