/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdint.h>

#if IS_ENABLED(CONFIG_ZMK_HID_PTP)
#include <zmk/hid-ptp/hid_ptp.h>

int zmk_usb_hid_send_ptp_report_to(const struct zmk_hid_ptp_instance *inst);
#endif // IS_ENABLED(CONFIG_ZMK_HID_PTP)
