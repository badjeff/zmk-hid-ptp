/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <zephyr/device.h>

#include <zmk/endpoints_types.h>

/* Five contact slots; declaration is limited by contact-count-max. */
#define ZMK_HID_PTP_MAX_CONTACTS 5

#if IS_ENABLED(CONFIG_ZMK_HID_PTP)

struct zmk_hid_ptp_config {
    uint32_t reg;
    uint8_t hid_binding_num;
    uint8_t report_id;
    uint8_t usage;
    uint8_t contact_count_max;
    uint16_t logical_x_max;
    uint16_t logical_y_max;
    uint16_t physical_x;
    uint16_t physical_y;
    uint8_t button_count;
    uint8_t caps_report_id;
    uint8_t hqa_report_id;
    uint8_t input_mode_report_id;
    uint8_t function_switch_report_id;
    uint8_t ble_report_queue_size;
    uint32_t keepalive_interval_ms;
};

struct zmk_hid_ptp_contact {
    uint8_t status; /* bit0 confidence, bit1 tip */
    uint8_t contact_id;
    uint16_t x;
    uint16_t y;
} __packed;

struct zmk_hid_ptp_report {
    uint8_t report_id;
    struct zmk_hid_ptp_contact contacts[ZMK_HID_PTP_MAX_CONTACTS];
    uint16_t scan_time;
    uint8_t contact_count;
    uint8_t buttons;
} __packed;

struct zmk_hid_ptp_data {
    struct zmk_hid_ptp_report report;
    bool contact_active[ZMK_HID_PTP_MAX_CONTACTS];
    bool contact_updated[ZMK_HID_PTP_MAX_CONTACTS];
    uint16_t last_x[ZMK_HID_PTP_MAX_CONTACTS];
    uint16_t last_y[ZMK_HID_PTP_MAX_CONTACTS];
    uint8_t buttons; /* shared button state across all forwarders */
    bool host_ready;                            /* handshake completed */
    struct zmk_endpoint_instance ready_endpoint; /* the endpoint that did it */
    uint8_t input_mode;
    uint8_t function_switches; /* bit0 = button switch, bit1 = surface switch */
};

struct zmk_hid_ptp_instance {
    const struct zmk_hid_ptp_config *config;
    struct zmk_hid_ptp_data *data;
};

extern const struct zmk_hid_ptp_instance *const zmk_hid_ptp_instances[];
extern const size_t zmk_hid_ptp_instance_count;

const struct zmk_hid_ptp_instance *zmk_hid_ptp_instance_get(uint32_t reg);

int zmk_hid_ptp_contact_set(const struct zmk_hid_ptp_instance *inst, uint8_t id, uint16_t x,
                            uint16_t y, bool tip);
void zmk_hid_ptp_frame_set(const struct zmk_hid_ptp_instance *inst, uint16_t scan_time);
uint8_t zmk_hid_ptp_active_count(const struct zmk_hid_ptp_instance *inst);
bool zmk_hid_ptp_host_ready(const struct zmk_hid_ptp_instance *inst);
bool zmk_hid_ptp_host_ready_check(const struct zmk_hid_ptp_instance *inst);
void zmk_hid_ptp_host_ready_set(const struct zmk_hid_ptp_instance *inst, bool ready);
void zmk_hid_ptp_buttons_set(const struct zmk_hid_ptp_instance *inst, uint8_t button, bool pressed);
uint8_t zmk_hid_ptp_buttons_get(const struct zmk_hid_ptp_instance *inst);
uint8_t *zmk_hid_ptp_report_data(const struct zmk_hid_ptp_instance *inst, size_t *len);
void zmk_hid_ptp_clear(const struct zmk_hid_ptp_instance *inst);

uint8_t zmk_hid_ptp_input_mode_get(const struct zmk_hid_ptp_instance *inst);
void zmk_hid_ptp_input_mode_set(const struct zmk_hid_ptp_instance *inst, uint8_t mode);
uint8_t zmk_hid_ptp_function_switch_get(const struct zmk_hid_ptp_instance *inst);
void zmk_hid_ptp_function_switch_set(const struct zmk_hid_ptp_instance *inst, uint8_t switches);

#endif // IS_ENABLED(CONFIG_ZMK_HID_PTP)
