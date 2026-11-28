/* SPDX-License-Identifier: Apache-2.0 */
#include "ultrasonic_filter.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static void echo_conversion(void) {
    CHECK(us_echo_to_cm(0, US_ECHO_TIMEOUT_US) == -1);
    CHECK(us_echo_to_cm(US_ECHO_TIMEOUT_US, US_ECHO_TIMEOUT_US) == -1);
    CHECK(us_echo_to_cm(30000, US_ECHO_TIMEOUT_US) == -1);
    CHECK(us_echo_to_cm(5831, US_ECHO_TIMEOUT_US) == 100);
    CHECK(us_echo_to_cm(8747, US_ECHO_TIMEOUT_US) == 150);
    CHECK(us_echo_to_cm(1749, US_ECHO_TIMEOUT_US) == 30);
    CHECK(us_echo_to_cm(24999, US_ECHO_TIMEOUT_US) == 429);
}

static void median_rejects_spikes(void) {
    us_filter_t f;
    us_filter_init(&f, 0);
    CHECK(us_filter_push(&f, 100) == 100);
    CHECK(us_filter_push(&f, 102) == 100); /* warm-up: lower median */
    CHECK(us_filter_push(&f, 400) == 102); /* single spike ignored */
    CHECK(us_filter_push(&f, 98) == 102);
    CHECK(us_filter_push(&f, 99) == 99);
}

static void dropout_does_not_hide_obstacle(void) {
    us_filter_t f;
    us_filter_init(&f, 0);
    CHECK(us_filter_push(&f, -1) == -1);
    CHECK(us_filter_push(&f, 80) == 80); /* first real echo shows immediately */
    CHECK(us_filter_push(&f, 82) == 82);
    CHECK(us_filter_push(&f, -1) == 82); /* one dropout */
    CHECK(us_filter_push(&f, -1) == -1); /* two of three missing: clear */
    CHECK(us_filter_push(&f, -1) == -1);
}

static void offset_applied_and_clamped(void) {
    us_filter_t f;
    us_filter_init(&f, -5);
    CHECK(us_filter_push(&f, 100) == 95);
    CHECK(us_filter_push(&f, -1) == 95);
    us_filter_init(&f, -5);
    CHECK(us_filter_push(&f, 3) == 0); /* never negative */
    us_filter_init(&f, 7);
    CHECK(us_filter_push(&f, -1) == -1); /* offset never invents an echo */
}

int main(void) {
    echo_conversion();
    median_rejects_spikes();
    dropout_does_not_hide_obstacle();
    offset_applied_and_clamped();
    puts("ultrasonic_filter: all tests passed");
    return 0;
}
