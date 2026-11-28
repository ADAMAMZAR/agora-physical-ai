/* SPDX-License-Identifier: Apache-2.0 */
/* No camera yet (#11 replaces this file): every capture fails, so Tier 2 ends in
 * ERROR:CAMERA_FAIL with the error tone. */
#include "camera/nav_camera.h"

int nav_camera_capture_jpeg(const uint8_t **jpeg, size_t *len) {
    *jpeg = NULL;
    *len = 0;
    return -1;
}

void nav_camera_release(void) {}
