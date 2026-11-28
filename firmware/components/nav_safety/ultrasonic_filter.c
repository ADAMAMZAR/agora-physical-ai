/* SPDX-License-Identifier: Apache-2.0 */
#include "ultrasonic_filter.h"

#include <string.h>

#define FAR INT32_MAX

int32_t us_echo_to_cm(uint32_t echo_us, uint32_t timeout_us) {
    if (echo_us == 0 || echo_us >= timeout_us) return -1;
    return (int32_t)(((uint64_t)echo_us * 100u + 2915u) / 5831u); /* us / 58.31, rounded */
}

void us_filter_init(us_filter_t *f, int32_t offset_cm) {
    memset(f, 0, sizeof(*f));
    f->offset_cm = offset_cm;
}

int32_t us_filter_push(us_filter_t *f, int32_t raw_cm) {
    f->window[f->next] = raw_cm < 0 ? FAR : raw_cm;
    f->next = (uint8_t)((f->next + 1) % US_MEDIAN_WINDOW);
    if (f->count < US_MEDIAN_WINDOW) f->count++;

    int32_t s[US_MEDIAN_WINDOW];
    memcpy(s, f->window, sizeof(s));
    for (int i = 1; i < f->count; ++i) /* insertion sort, n <= 3 */
        for (int j = i; j > 0 && s[j - 1] > s[j]; --j) {
            int32_t t = s[j];
            s[j] = s[j - 1];
            s[j - 1] = t;
        }
    /* Lower median while warming up (2 samples), so a real obstacle shows at once. */
    int32_t m = s[(f->count - 1) / 2];
    if (m == FAR) return -1;
    m += f->offset_cm;
    return m < 0 ? 0 : m;
}
