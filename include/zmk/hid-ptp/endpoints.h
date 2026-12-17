/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <zmk/endpoints.h>

#if IS_ENABLED(CONFIG_ZMK_HID_PTP)
#include <zmk/hid-ptp/hid_ptp.h>

int zmk_endpoints_send_ptp_report_to(const struct zmk_hid_ptp_instance *inst);
#endif // IS_ENABLED(CONFIG_ZMK_HID_PTP)
