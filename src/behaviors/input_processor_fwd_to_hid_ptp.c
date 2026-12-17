/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_input_processor_fwd_to_hid_ptp

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/util.h>
#include <drivers/input_processor.h>
#include <zephyr/input/input.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/hid-ptp/endpoints.h>
#include <zmk/hid-ptp/hid_ptp.h>

struct fwd_to_hid_ptp_config {
    uint32_t hid_reg;
    bool feed_forward;
    bool trans_until_host_ready;
    uint8_t mt_slot_offset;
};

struct fwd_to_hid_ptp_data {
    const struct device *dev;
    const struct zmk_hid_ptp_instance *hid;
    uint8_t slot_offset;
    struct {
        int8_t slot;
        uint16_t x[ZMK_HID_PTP_MAX_CONTACTS];
        uint16_t y[ZMK_HID_PTP_MAX_CONTACTS];
        bool tip[ZMK_HID_PTP_MAX_CONTACTS];
        bool updated[ZMK_HID_PTP_MAX_CONTACTS];
    } state;
    struct k_work_delayable keepalive_work;
    uint32_t keepalive_ms;
    int64_t last_activity;
    bool was_ready;
};

/* Drop cached touch state when the host handshake flips or the host leaves. */
static void reset_fwd_state(struct fwd_to_hid_ptp_data *data) {
    memset(&data->state, 0, sizeof(data->state));
    zmk_hid_ptp_clear(data->hid);
    data->was_ready = zmk_hid_ptp_host_ready(data->hid);
    data->last_activity = k_uptime_get();
}

static void handle_event_abs(struct fwd_to_hid_ptp_data *data, struct input_event *event) {
    int8_t slot = data->state.slot;

    switch (event->code) {
    case INPUT_ABS_MT_SLOT:
        data->state.slot =
            (int8_t)CLAMP(event->value + data->slot_offset, 0, ZMK_HID_PTP_MAX_CONTACTS - 1);
        break;
    case INPUT_ABS_X:
        if (slot >= 0 && slot < ZMK_HID_PTP_MAX_CONTACTS) {
            data->state.x[slot] = CLAMP(event->value, 0, data->hid->config->logical_x_max);
            data->state.updated[slot] = true;
        }
        break;
    case INPUT_ABS_Y:
        if (slot >= 0 && slot < ZMK_HID_PTP_MAX_CONTACTS) {
            data->state.y[slot] = CLAMP(event->value, 0, data->hid->config->logical_y_max);
            data->state.updated[slot] = true;
        }
        break;
    case INPUT_ABS_Z:
        if (slot >= 0 && slot < ZMK_HID_PTP_MAX_CONTACTS) {
            data->state.tip[slot] = event->value > 0;
            data->state.updated[slot] = true;
        }
        break;
    case INPUT_BTN_0:
    case INPUT_BTN_1:
    case INPUT_BTN_2:
    case INPUT_BTN_3:
    case INPUT_BTN_4:
        /* Buttons are shared per HID instance, not per forwarder: a pad frame
         * must not mask a button pressed through another listener. */
        zmk_hid_ptp_buttons_set(data->hid, event->code - INPUT_BTN_0, event->value > 0);
        break;
    default:
        break;
    }
}

static void send_report(struct fwd_to_hid_ptp_data *data) {
    bool released = false;

    for (uint8_t i = 0; i < ZMK_HID_PTP_MAX_CONTACTS; i++) {
        if (data->state.updated[i]) {
            if (!data->state.tip[i]) {
                released = true;
            }
            zmk_hid_ptp_contact_set(data->hid, i, data->state.x[i], data->state.y[i],
                                    data->state.tip[i]);
            data->state.updated[i] = false;
        }
    }
    /* PTP Scan Time is in 100 us ticks, not milliseconds. */
    zmk_hid_ptp_frame_set(data->hid, (uint16_t)((k_uptime_get() * 10) & 0xffff));
    zmk_endpoints_send_ptp_report_to(data->hid);

    /* Send an immediate count=0 frame after a lift. Without it the host
     * keeps the old contact alive until its own timeout, which delays the
     * next touch and breaks fresh taps. */
    if (released && zmk_hid_ptp_active_count(data->hid) == 0) {
        zmk_hid_ptp_frame_set(data->hid, (uint16_t)((k_uptime_get() * 10) & 0xffff));
        zmk_endpoints_send_ptp_report_to(data->hid);
        LOG_DBG("PTP release frame: count=0");
    }

    LOG_DBG("PTP frame: count=%d btn=%d", zmk_hid_ptp_active_count(data->hid),
            zmk_hid_ptp_buttons_get(data->hid));
}

static void keepalive_work_fn(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct fwd_to_hid_ptp_data *data =
        CONTAINER_OF(dwork, struct fwd_to_hid_ptp_data, keepalive_work);
    const struct fwd_to_hid_ptp_config *config = data->dev->config;
    bool active = false;

    if (config->trans_until_host_ready) {
        bool ready = zmk_hid_ptp_host_ready_check(data->hid);
        if (!ready && data->was_ready) {
            reset_fwd_state(data);
            LOG_DBG("PTP host gone: fallback chain active");
        }
        /* Never emit PTP reports while the fallback chain is feeding gestures. */
        if (!ready) {
            k_work_reschedule(&data->keepalive_work, K_MSEC(data->keepalive_ms));
            return;
        }
    }

    for (uint8_t i = 0; i < ZMK_HID_PTP_MAX_CONTACTS; i++) {
        if (data->state.tip[i]) {
            active = true;
            break;
        }
    }
    if (active || k_uptime_get() - data->last_activity < 100) {
        send_report(data);
    }
    k_work_reschedule(&data->keepalive_work, K_MSEC(data->keepalive_ms));
}

static int fwd_to_hid_ptp_handle_event(const struct device *dev, struct input_event *event,
                                       uint32_t param1, uint32_t param2,
                                       struct zmk_input_processor_state *state) {
    struct fwd_to_hid_ptp_data *data = (struct fwd_to_hid_ptp_data *)dev->data;
    const struct fwd_to_hid_ptp_config *config = dev->config;

    ARG_UNUSED(param1);
    ARG_UNUSED(param2);
    ARG_UNUSED(state);

    data->last_activity = k_uptime_get();

    if (config->trans_until_host_ready) {
        bool ready = zmk_hid_ptp_host_ready_check(data->hid);
        if (!ready) {
            if (data->was_ready) {
                reset_fwd_state(data);
            }
            /* Idle: let the next processor (gesture engine) consume the event. */
            return ZMK_INPUT_PROC_CONTINUE;
        }
        if (!data->was_ready) {
            /* Handshake just completed: drop any state cached during fallback. */
            reset_fwd_state(data);
        }
    }

    handle_event_abs(data, event);

    if (event->sync) {
        send_report(data);
    }

    return config->feed_forward ? ZMK_INPUT_PROC_CONTINUE : ZMK_INPUT_PROC_STOP;
}

static struct zmk_input_processor_driver_api fwd_to_hid_ptp_driver_api = {
    .handle_event = fwd_to_hid_ptp_handle_event,
};

static int fwd_to_hid_ptp_init(const struct device *dev) {
    struct fwd_to_hid_ptp_data *data = dev->data;
    const struct fwd_to_hid_ptp_config *config = dev->config;

    data->dev = dev;
    data->slot_offset = config->mt_slot_offset;
    data->hid = zmk_hid_ptp_instance_get(config->hid_reg);
    if (data->hid == NULL) {
        LOG_ERR("No HID PTP instance for hid-reg %u", config->hid_reg);
        return -ENODEV;
    }
    data->keepalive_ms = data->hid->config->keepalive_interval_ms;
    if (data->keepalive_ms > 0 || config->trans_until_host_ready) {
        if (data->keepalive_ms == 0) {
            data->keepalive_ms = 1000;
        }
        data->was_ready = zmk_hid_ptp_host_ready(data->hid);
        k_work_init_delayable(&data->keepalive_work, keepalive_work_fn);
        k_work_reschedule(&data->keepalive_work, K_MSEC(data->keepalive_ms));
    }
    return 0;
};

#define INST(n)                                                                                    \
    static struct fwd_to_hid_ptp_data fwd_to_hid_ptp_data_##n = {};                                \
    static const struct fwd_to_hid_ptp_config fwd_to_hid_ptp_config_##n = {                        \
        .hid_reg = DT_INST_PROP(n, hid_reg),                                                       \
        .feed_forward = DT_INST_PROP(n, feed_forward),                                             \
        .trans_until_host_ready = DT_INST_PROP(n, trans_until_host_ready),                         \
        .mt_slot_offset = DT_INST_PROP(n, mt_slot_offset),                                         \
    };                                                                                             \
    DEVICE_DT_INST_DEFINE(n, fwd_to_hid_ptp_init, NULL, &fwd_to_hid_ptp_data_##n,                  \
                          &fwd_to_hid_ptp_config_##n, POST_KERNEL,                                 \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &fwd_to_hid_ptp_driver_api);

DT_INST_FOREACH_STATUS_OKAY(INST)
