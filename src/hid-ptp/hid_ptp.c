/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_hid_ptp

#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(hid_ptp, CONFIG_ZMK_HID_PTP_LOG_LEVEL);

#include <zmk/endpoints.h>
#if IS_ENABLED(CONFIG_ZMK_USB)
#include <zmk/usb.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#endif

#include <zmk/hid-ptp/hid_ptp.h>

#if IS_ENABLED(CONFIG_ZMK_HID_PTP)

BUILD_ASSERT(sizeof(struct zmk_hid_ptp_report) == 35, "PTP report must be 35 bytes");

#define ZMK_HID_PTP_EMPTY_REPORT(rid)                                                              \
    { .report_id = (rid) }

#define DEFINE_DT_INSTANCE(n)                                                                      \
    static const struct zmk_hid_ptp_config zmk_hid_ptp_config_##n = {                              \
        .reg = DT_INST_REG_ADDR(n),                                                                \
        .hid_binding_num = DT_INST_PROP(n, hid_binding_num),                                       \
        .report_id = DT_INST_PROP(n, report_id),                                                   \
        .usage = DT_INST_PROP(n, usage),                                                           \
        .contact_count_max = DT_INST_PROP(n, contact_count_max),                                   \
        .logical_x_max = DT_INST_PROP(n, logical_x_max),                                           \
        .logical_y_max = DT_INST_PROP(n, logical_y_max),                                           \
        .physical_x = DT_INST_PROP(n, physical_x),                                                 \
        .physical_y = DT_INST_PROP(n, physical_y),                                                 \
        .button_count = DT_INST_PROP(n, button_count),                                             \
        .caps_report_id = DT_INST_PROP(n, caps_report_id),                                         \
        .hqa_report_id = DT_INST_PROP(n, hqa_report_id),                                           \
        .input_mode_report_id = DT_INST_PROP(n, input_mode_report_id),                             \
        .function_switch_report_id = DT_INST_PROP(n, function_switch_report_id),                   \
        .ble_report_queue_size = DT_INST_PROP(n, ble_report_queue_size),                           \
        .keepalive_interval_ms = DT_INST_PROP(n, keepalive_interval_ms),                           \
    };                                                                                             \
    static struct zmk_hid_ptp_data zmk_hid_ptp_data_##n = {                                        \
        .report = ZMK_HID_PTP_EMPTY_REPORT(DT_INST_PROP(n, report_id)),                            \
        .function_switches = 0x03,                                                                 \
    };                                                                                             \
    static const struct zmk_hid_ptp_instance zmk_hid_ptp_instance_##n = {                          \
        .config = &zmk_hid_ptp_config_##n,                                                         \
        .data = &zmk_hid_ptp_data_##n,                                                             \
    };

DT_INST_FOREACH_STATUS_OKAY(DEFINE_DT_INSTANCE)

#define REF_DT_INSTANCE(n) &zmk_hid_ptp_instance_##n,

const struct zmk_hid_ptp_instance *const zmk_hid_ptp_instances[] = {
    DT_INST_FOREACH_STATUS_OKAY(REF_DT_INSTANCE)};

const size_t zmk_hid_ptp_instance_count = ARRAY_SIZE(zmk_hid_ptp_instances);

static bool instances_valid;

static int validate_instances(void) {
    instances_valid = false;
    for (size_t i = 0; i < zmk_hid_ptp_instance_count; i++) {
        const struct zmk_hid_ptp_instance *a = zmk_hid_ptp_instances[i];
        if (a == NULL || a->config == NULL) {
            return -ENODEV;
        }
        if (a->config->hid_binding_num == 0) {
            LOG_ERR("Invalid PTP HID binding number 0; HID_0 is reserved");
            return -EINVAL;
        }
        if (a->config->contact_count_max < 1 || a->config->contact_count_max > 5) {
            LOG_ERR("Invalid contact-count-max %u", a->config->contact_count_max);
            return -EINVAL;
        }
        for (size_t j = i + 1; j < zmk_hid_ptp_instance_count; j++) {
            const struct zmk_hid_ptp_instance *b = zmk_hid_ptp_instances[j];
            if (b == NULL || b->config == NULL) {
                return -ENODEV;
            }
            if (a->config->reg == b->config->reg) {
                LOG_ERR("Duplicate PTP reg %u", a->config->reg);
                return -EINVAL;
            }
            if (a->config->hid_binding_num == b->config->hid_binding_num) {
                LOG_ERR("Duplicate PTP HID_%u binding", a->config->hid_binding_num);
                return -EINVAL;
            }
        }
    }
    instances_valid = true;
    return 0;
}

SYS_INIT(validate_instances, PRE_KERNEL_1, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT);

const struct zmk_hid_ptp_instance *zmk_hid_ptp_instance_get(uint32_t reg) {
    if (!instances_valid) {
        return NULL;
    }
    for (size_t i = 0; i < zmk_hid_ptp_instance_count; i++) {
        if (zmk_hid_ptp_instances[i]->config->reg == reg) {
            return zmk_hid_ptp_instances[i];
        }
    }
    return NULL;
}

int zmk_hid_ptp_contact_set(const struct zmk_hid_ptp_instance *inst, uint8_t id, uint16_t x,
                            uint16_t y, bool tip) {
    if (inst == NULL || inst->data == NULL || id >= ZMK_HID_PTP_MAX_CONTACTS) {
        return -EINVAL;
    }
    struct zmk_hid_ptp_data *data = inst->data;
    struct zmk_hid_ptp_contact *base = &data->report.contacts[id];

    base->status = (tip ? BIT(1) : 0) | BIT(0); /* confidence always set */
    base->contact_id = id;
    base->x = x;
    base->y = y;
    data->last_x[id] = x;
    data->last_y[id] = y;
    data->contact_active[id] = tip;
    data->contact_updated[id] = true;
    return 0;
}

uint8_t zmk_hid_ptp_active_count(const struct zmk_hid_ptp_instance *inst) {
    if (inst == NULL || inst->data == NULL) {
        return 0;
    }
    uint8_t count = 0;
    for (uint8_t i = 0; i < ZMK_HID_PTP_MAX_CONTACTS; i++) {
        if (inst->data->contact_active[i]) {
            count++;
        }
    }
    return count;
}

static bool host_present(const struct zmk_endpoint_instance *endpoint) {
    switch (endpoint->transport) {
#if IS_ENABLED(CONFIG_ZMK_USB)
    case ZMK_TRANSPORT_USB: {
        enum usb_dc_status_code status = zmk_usb_get_status();
        return status != USB_DC_SUSPEND && status != USB_DC_ERROR && status != USB_DC_RESET &&
               status != USB_DC_DISCONNECTED && status != USB_DC_UNKNOWN;
    }
#endif /* CONFIG_ZMK_USB */
#if IS_ENABLED(CONFIG_ZMK_BLE)
    case ZMK_TRANSPORT_BLE:
        return zmk_ble_active_profile_is_connected() &&
               zmk_ble_active_profile_index() == endpoint->ble.profile_index;
#endif /* CONFIG_ZMK_BLE */
    default:
        return false;
    }
}

static void host_ready_update(const struct zmk_hid_ptp_instance *inst, bool ready) {
    if (inst == NULL || inst->data == NULL) {
        return;
    }
    if (ready) {
        inst->data->ready_endpoint = zmk_endpoint_get_selected();
        inst->data->host_ready = true;
    } else {
        inst->data->host_ready = false;
    }
}

bool zmk_hid_ptp_host_ready(const struct zmk_hid_ptp_instance *inst) {
    if (inst == NULL || inst->data == NULL || !inst->data->host_ready) {
        return false;
    }
    return zmk_endpoint_instance_eq(inst->data->ready_endpoint, zmk_endpoint_get_selected());
}

bool zmk_hid_ptp_host_ready_check(const struct zmk_hid_ptp_instance *inst) {
    if (inst == NULL || inst->data == NULL || !inst->data->host_ready) {
        return false;
    }
    if (!zmk_endpoint_instance_eq(inst->data->ready_endpoint, zmk_endpoint_get_selected()) ||
        !host_present(&inst->data->ready_endpoint)) {
        LOG_DBG("PTP ready cleared: handshake endpoint gone/changed");
        host_ready_update(inst, false);
        return false;
    }
    return true;
}

void zmk_hid_ptp_host_ready_set(const struct zmk_hid_ptp_instance *inst, bool ready) {
    host_ready_update(inst, ready);
}

void zmk_hid_ptp_frame_set(const struct zmk_hid_ptp_instance *inst, uint16_t scan_time) {
    if (inst == NULL || inst->data == NULL) {
        return;
    }

    struct zmk_hid_ptp_data *data = inst->data;
    uint8_t max_buttons = MIN(inst->config->button_count, 8);
    uint8_t mask = max_buttons >= 8 ? 0xff : (uint8_t)BIT_MASK(max_buttons);
    uint8_t count = 0;

    /* Count is shared across all forwarders feeding this instance: a contact
     * reported this frame includes lift frames (tip clear, position held). */
    for (uint8_t i = 0; i < ZMK_HID_PTP_MAX_CONTACTS; i++) {
        if (data->contact_active[i] || data->contact_updated[i]) {
            count++;
        }
        data->contact_updated[i] = false;
    }

    data->report.scan_time = scan_time;
    data->report.contact_count = count;
    data->report.buttons = data->buttons & mask;
}

void zmk_hid_ptp_buttons_set(const struct zmk_hid_ptp_instance *inst, uint8_t button,
                             bool pressed) {
    if (inst == NULL || inst->data == NULL || button >= MIN(inst->config->button_count, 8)) {
        return;
    }
    WRITE_BIT(inst->data->buttons, button, pressed);
}

uint8_t zmk_hid_ptp_buttons_get(const struct zmk_hid_ptp_instance *inst) {
    return inst == NULL || inst->data == NULL ? 0 : inst->data->buttons;
}

uint8_t *zmk_hid_ptp_report_data(const struct zmk_hid_ptp_instance *inst, size_t *len) {
    if (inst == NULL || inst->data == NULL) {
        return NULL;
    }

    // LOG_DBG("");
    if (len != NULL) {
        *len = sizeof(inst->data->report);
    }
    return (uint8_t *)&inst->data->report;
}

void zmk_hid_ptp_clear(const struct zmk_hid_ptp_instance *inst) {
    if (inst == NULL || inst->data == NULL) {
        return;
    }

    // LOG_DBG("");
    memset(&inst->data->report, 0, sizeof(inst->data->report));
    memset(inst->data->contact_active, 0, sizeof(inst->data->contact_active));
    memset(inst->data->contact_updated, 0, sizeof(inst->data->contact_updated));
    inst->data->buttons = 0;
    inst->data->report.report_id = inst->config->report_id;
}

uint8_t zmk_hid_ptp_input_mode_get(const struct zmk_hid_ptp_instance *inst) {
    return inst == NULL || inst->data == NULL ? 0 : inst->data->input_mode;
}

void zmk_hid_ptp_input_mode_set(const struct zmk_hid_ptp_instance *inst, uint8_t mode) {
    if (inst != NULL && inst->data != NULL) {
        inst->data->input_mode = mode;
        /* PTP mode 3 is the host's "start reporting" signal; 0 resets it. */
        if (mode == 0x03) {
            host_ready_update(inst, true);
        } else if (mode == 0x00) {
            host_ready_update(inst, false);
        }
    }
}

uint8_t zmk_hid_ptp_function_switch_get(const struct zmk_hid_ptp_instance *inst) {
    return inst == NULL || inst->data == NULL ? 0 : inst->data->function_switches;
}

void zmk_hid_ptp_function_switch_set(const struct zmk_hid_ptp_instance *inst, uint8_t switches) {
    if (inst != NULL && inst->data != NULL) {
        inst->data->function_switches = switches & BIT_MASK(2);
    }
}

#endif /* IS_ENABLED(CONFIG_ZMK_HID_PTP) */
