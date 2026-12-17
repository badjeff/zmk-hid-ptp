/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#include <zmk/endpoints.h>
#include <zmk/hid.h>
#include <zmk/usb_hid.h>
#include <zmk/hog.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(hid_ptp, CONFIG_ZMK_HID_PTP_LOG_LEVEL);

#include <zmk/hid-ptp/endpoints.h>
#include <zmk/hid-ptp/usb_hid.h>
#include <zmk/hid-ptp/hog_ptp.h>

#if IS_ENABLED(CONFIG_ZMK_HID_PTP)

int zmk_endpoints_send_ptp_report_to(const struct zmk_hid_ptp_instance *inst) {
    if (inst == NULL) {
        return -EINVAL;
    }

    struct zmk_endpoint_instance current = zmk_endpoint_get_selected();
    switch (current.transport) {
#if IS_ENABLED(CONFIG_ZMK_USB)
    case ZMK_TRANSPORT_USB: {
        int err = zmk_usb_hid_send_ptp_report_to(inst);
        if (err) {
            LOG_ERR("PTP USB send failed: %d", err);
        }
        return err;
    }
#else
    case ZMK_TRANSPORT_USB:
        break;
#endif
#if IS_ENABLED(CONFIG_ZMK_BLE)
    case ZMK_TRANSPORT_BLE: {
        size_t len = 0;
        uint8_t *data = zmk_hid_ptp_report_data(inst, &len);
        if (data == NULL) {
            return -ENODEV;
        }
        int err = zmk_hog_send_ptp_report_to(inst, data, len);
        if (err) {
            LOG_ERR("PTP HOG send failed: %d", err);
        }
        return err;
    }
#else
    case ZMK_TRANSPORT_BLE:
        break;
#endif
    case ZMK_TRANSPORT_NONE:
        return 0;
    }
    return -ENOTSUP;
}

#endif /* IS_ENABLED(CONFIG_ZMK_HID_PTP) */
