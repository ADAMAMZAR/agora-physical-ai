/* SPDX-License-Identifier: Apache-2.0 */
/* HC-SR04 math (CONTRACTS.md §2). Pure: no IDF calls. -1 always means "no echo / out of range". */
#ifndef NAV_ULTRASONIC_FILTER_H_
#define NAV_ULTRASONIC_FILTER_H_

#include <stdint.h>

#define US_ECHO_TIMEOUT_US 25000u /* ~4.3 m */
#define US_MEDIAN_WINDOW 3

/* Round-trip echo width -> cm at 343 m/s (us / 58.3). 0 or >= timeout_us -> -1. */
int32_t us_echo_to_cm(uint32_t echo_us, uint32_t timeout_us);

typedef struct {
    int32_t window[US_MEDIAN_WINDOW];
    uint8_t count, next;
    int32_t offset_cm; /* US_CAL_OFFSET_CM: added to every valid reading */
} us_filter_t;

void us_filter_init(us_filter_t *f, int32_t offset_cm);

/* Push a raw reading (cm or -1); returns the median of the last <= 3 readings with the
 * offset applied, or -1. A missing echo counts as "far", so one dropout between two
 * real readings does not hide the obstacle. */
int32_t us_filter_push(us_filter_t *f, int32_t raw_cm);

#endif /* NAV_ULTRASONIC_FILTER_H_ */
