/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_hid_ptp

#include <stdio.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/usb/usb_device.h>
#include <zephyr/usb/class/usb_hid.h>

#include <zmk/usb.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(hid_ptp, CONFIG_ZMK_HID_PTP_LOG_LEVEL);

#include <zmk/hid-ptp/hid.h>
#include <zmk/hid-ptp/hid_ptp.h>
#include <zmk/hid-ptp/usb_hid.h>

#if IS_ENABLED(CONFIG_ZMK_HID_PTP)

#define HID_GET_REPORT_TYPE_MASK 0xff00
#define HID_GET_REPORT_ID_MASK 0x00ff
#define HID_REPORT_TYPE_INPUT 0x100
#define HID_REPORT_TYPE_FEATURE 0x300

static const uint8_t default_hqa_blob[256] = {0};

struct zmk_usb_hid_ptp_state {
    const struct device *hid_dev;
    struct k_sem sem;
    const struct zmk_hid_ptp_instance *inst;
};

static int get_report(struct zmk_usb_hid_ptp_state *state, struct usb_setup_packet *setup,
                      int32_t *len, uint8_t **data) {
    uint16_t type = setup->wValue & HID_GET_REPORT_TYPE_MASK;
    uint8_t id = setup->wValue & HID_GET_REPORT_ID_MASK;

    if (state->inst == NULL) {
        return -ENODEV;
    }
    const struct zmk_hid_ptp_config *cfg = state->inst->config;

    if (type == HID_REPORT_TYPE_FEATURE && id == cfg->caps_report_id) {
        /* On-wire: report ID + 1 byte (4 bits max contacts + 4 bits pad type). */
        static uint8_t caps[2];
        caps[0] = cfg->caps_report_id;
        caps[1] = (uint8_t)(cfg->contact_count_max & 0x0f); /* click-pad */
        *data = caps;
        *len = sizeof(caps);
        return 0;
    }
    if (type == HID_REPORT_TYPE_FEATURE && id == cfg->hqa_report_id) {
        static uint8_t hqa[1 + sizeof(default_hqa_blob)];
        hqa[0] = cfg->hqa_report_id;
        memcpy(&hqa[1], default_hqa_blob, sizeof(default_hqa_blob));
        *data = hqa;
        *len = sizeof(hqa);
        return 0;
    }
    if (type == HID_REPORT_TYPE_INPUT && id == cfg->report_id) {
        size_t sz = 0;
        uint8_t *report = zmk_hid_ptp_report_data(state->inst, &sz);
        if (report == NULL) {
            return -ENODEV;
        }
        *data = report;
        *len = (int32_t)sz;
        return 0;
    }
    if (type == HID_REPORT_TYPE_FEATURE && id == cfg->input_mode_report_id) {
        static uint8_t mode[2];
        mode[0] = cfg->input_mode_report_id;
        mode[1] = zmk_hid_ptp_input_mode_get(state->inst);
        *data = mode;
        *len = sizeof(mode);
        return 0;
    }
    if (type == HID_REPORT_TYPE_FEATURE && id == cfg->function_switch_report_id) {
        static uint8_t switches[2];
        switches[0] = cfg->function_switch_report_id;
        switches[1] = zmk_hid_ptp_function_switch_get(state->inst);
        *data = switches;
        *len = sizeof(switches);
        return 0;
    }
    return -EINVAL;
}

static int set_report(struct zmk_usb_hid_ptp_state *state, struct usb_setup_packet *setup,
                      int32_t *len, uint8_t **data) {
    uint16_t type = setup->wValue & HID_GET_REPORT_TYPE_MASK;
    uint8_t id = setup->wValue & HID_GET_REPORT_ID_MASK;

    if (state->inst == NULL || type != HID_REPORT_TYPE_FEATURE || *data == NULL || len == NULL ||
        *len < 2) {
        return -EINVAL;
    }
    const struct zmk_hid_ptp_config *cfg = state->inst->config;
    /* On-wire buffer: byte 0 = report ID, byte 1 = feature value. */
    if (id == cfg->input_mode_report_id) {
        uint8_t mode = (*data)[1];
        zmk_hid_ptp_input_mode_set(state->inst, mode);
        LOG_DBG("SET_FEATURE input_mode=0x%02X ready=%d", mode,
                zmk_hid_ptp_host_ready(state->inst));
        return 0;
    }
    if (id == cfg->function_switch_report_id) {
        zmk_hid_ptp_function_switch_set(state->inst, (*data)[1]);
        LOG_DBG("SET_FEATURE switches=0x%02X", (*data)[1]);
        return 0;
    }
    return -ENOTSUP;
}

static void in_ready_cb(const struct device *dev, struct zmk_usb_hid_ptp_state *state) {
    ARG_UNUSED(dev);
    k_sem_give(&state->sem);
}

static int send_data(struct zmk_usb_hid_ptp_state *state, uint8_t *data, size_t len) {
    if (data == NULL || state->hid_dev == NULL) {
        return -ENODEV;
    }
    switch (zmk_usb_get_status()) {
    case USB_DC_SUSPEND:
        return usb_wakeup_request();
    case USB_DC_ERROR:
    case USB_DC_RESET:
    case USB_DC_DISCONNECTED:
    case USB_DC_UNKNOWN:
        return -ENODEV;
    default:
        int rc = k_sem_take(&state->sem, K_MSEC(30));
        int err = rc == 0 ? hid_int_ep_write(state->hid_dev, data, len, NULL) : rc;
        if (err) {
            k_sem_give(&state->sem);
            LOG_DBG("PTP int write err=%d len=%d id=%#x", err, len, data[0]);
        } else {
            LOG_DBG("PTP int write ok len=%d id=%#x", len, data[0]);
        }
        return err;
    }
}

static int send_report(struct zmk_usb_hid_ptp_state *state) {
    size_t len = 0;
    uint8_t *data = zmk_hid_ptp_report_data(state->inst, &len);
    return send_data(state, data, len);
}

static int init_state(struct zmk_usb_hid_ptp_state *state, const uint8_t *desc, size_t desc_len,
                      const struct hid_ops *ops) {
    char hid_name[sizeof("HID_255")];
    if (state->inst == NULL) {
        return -ENODEV;
    }
    k_sem_init(&state->sem, 1, 1);
    snprintf(hid_name, sizeof(hid_name), "HID_%u", state->inst->config->hid_binding_num);
    state->hid_dev = device_get_binding(hid_name);
    if (state->hid_dev == NULL) {
        LOG_ERR("Unable to locate HID device %s", hid_name);
        return -EINVAL;
    }
    usb_hid_register_device(state->hid_dev, desc, desc_len, ops);
    usb_hid_init(state->hid_dev);
    return 0;
}

#define DEFINE_USB_INST(n)                                                                         \
    static const uint8_t hid_report_desc_##n[] = ZMK_HID_PTP_REPORT_DESC(                          \
        DT_INST_PROP(n, report_id), DT_INST_PROP(n, usage), DT_INST_PROP(n, contact_count_max),    \
        DT_INST_PROP(n, logical_x_max), DT_INST_PROP(n, logical_y_max),                            \
        DT_INST_PROP(n, physical_x), DT_INST_PROP(n, physical_y), DT_INST_PROP(n, button_count),   \
        DT_INST_PROP(n, caps_report_id), DT_INST_PROP(n, hqa_report_id),                           \
        DT_INST_PROP(n, input_mode_report_id), DT_INST_PROP(n, function_switch_report_id));        \
    static struct zmk_usb_hid_ptp_state usb_state_##n;                                             \
    static int get_report_##n(const struct device *dev, struct usb_setup_packet *setup,            \
                              int32_t *len, uint8_t **data) {                                      \
        ARG_UNUSED(dev);                                                                           \
        return get_report(&usb_state_##n, setup, len, data);                                       \
    }                                                                                              \
    static void in_ready_##n(const struct device *dev) { in_ready_cb(dev, &usb_state_##n); }       \
    static int set_report_##n(const struct device *dev, struct usb_setup_packet *setup,            \
                              int32_t *len, uint8_t **data) {                                      \
        ARG_UNUSED(dev);                                                                           \
        return set_report(&usb_state_##n, setup, len, data);                                       \
    }                                                                                              \
    static const struct hid_ops usb_ops_##n = {                                                    \
        .int_in_ready = in_ready_##n,                                                              \
        .get_report = get_report_##n,                                                              \
        .set_report = set_report_##n,                                                              \
    };                                                                                             \
    static int send_##n(void) { return send_report(&usb_state_##n); }                              \
    static int init_##n(void) {                                                                    \
        usb_state_##n.inst = zmk_hid_ptp_instance_get(DT_INST_REG_ADDR(n));                        \
        return init_state(&usb_state_##n, hid_report_desc_##n, sizeof(hid_report_desc_##n),        \
                          &usb_ops_##n);                                                           \
    }

DT_INST_FOREACH_STATUS_OKAY(DEFINE_USB_INST)

#define INIT_USB_INST(n)                                                                           \
    do {                                                                                           \
        int err = init_##n();                                                                      \
        if (err) {                                                                                 \
            return err;                                                                            \
        }                                                                                          \
    } while (0);

#define SEND_USB_INST(n)                                                                           \
    if (inst == zmk_hid_ptp_instance_get(DT_INST_REG_ADDR(n))) {                                   \
        return send_##n();                                                                         \
    }

static int zmk_usb_hid_init_ptp(void) {
    DT_INST_FOREACH_STATUS_OKAY(INIT_USB_INST)
    return 0;
}

int zmk_usb_hid_send_ptp_report_to(const struct zmk_hid_ptp_instance *inst) {
    if (inst == NULL) {
        return -EINVAL;
    }
    DT_INST_FOREACH_STATUS_OKAY(SEND_USB_INST)
    return -ENODEV;
}

SYS_INIT(zmk_usb_hid_init_ptp, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

#endif /* IS_ENABLED(CONFIG_ZMK_HID_PTP) */
