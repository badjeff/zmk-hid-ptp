/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#if IS_ENABLED(CONFIG_ZMK_HID_PTP)
#include <zmk/hid-ptp/hid_ptp.h>

int zmk_hog_send_ptp_report_to(const struct zmk_hid_ptp_instance *inst, uint8_t *data, size_t len);
#endif // IS_ENABLED(CONFIG_ZMK_HID_PTP)
