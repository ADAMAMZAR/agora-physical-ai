/* SPDX-License-Identifier: Apache-2.0 */
#ifndef NAV_CAMERA_H_
#define NAV_CAMERA_H_

#include <stddef.h>
#include <stdint.h>

/* Capture one JPEG (<= 640x480, <= 80 KB, CONTRACTS §4.2). 0 on success; the buffer stays
 * valid until nav_camera_release(). Called from the Tier 2 task only. Implemented by #11. */
int nav_camera_capture_jpeg(const uint8_t **jpeg, size_t *len);
void nav_camera_release(void);

#endif /* NAV_CAMERA_H_ */
