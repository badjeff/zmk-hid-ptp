/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <zephyr/usb/class/usb_hid.h>
#include <zmk/hid.h>
#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>

/* ---- PTP: Windows Precision Touchpad / macOS native multitouch ---------
 * New descriptor family; ZMK_HID_MOU2ND_REPORT_DESC above is unchanged.
 */
#define ZMK_PTP_B0(v) ((v)&0xFF)
#define ZMK_PTP_B1(v) (((v) >> 8) & 0xFF)
#define ZMK_PTP_UNIT_EXP(exp) HID_ITEM(HID_ITEM_TAG_UNIT_EXPONENT, HID_ITEM_TYPE_GLOBAL, 1), (exp)
#define ZMK_PTP_UNIT16(a, b) HID_ITEM(HID_ITEM_TAG_UNIT, HID_ITEM_TYPE_GLOBAL, 2), (a), (b)
#define ZMK_PTP_PHYS_MAX16(a, b)                                                                   \
    HID_ITEM(HID_ITEM_TAG_PHYSICAL_MAX, HID_ITEM_TYPE_GLOBAL, 2), (a), (b)
#define ZMK_PTP_PHYS_MAX32(a, b, c, d)                                                             \
    HID_ITEM(HID_ITEM_TAG_PHYSICAL_MAX, HID_ITEM_TYPE_GLOBAL, 3), (a), (b), (c), (d)
#define ZMK_PTP_USAGE_PAGE16(lo, hi)                                                               \
    HID_ITEM(HID_ITEM_TAG_USAGE_PAGE, HID_ITEM_TYPE_GLOBAL, 2), (lo), (hi)
#define ZMK_PTP_REPORT_COUNT16(lo, hi)                                                             \
    HID_ITEM(HID_ITEM_TAG_REPORT_COUNT, HID_ITEM_TYPE_GLOBAL, 2), (lo), (hi)

#define ZMK_PTP_BYTES_0 0x00
#define ZMK_PTP_BYTES_1 0x01

// clang-format off
/* Apple-style extras: Width/Height/Tip Pressure + vendor 0xFF00:0x02..0x07. */
#define ZMK_PTP_FINGER_EXTRAS_0
#define ZMK_PTP_FINGER_EXTRAS_1                                                                    \
    HID_USAGE_PAGE(HID_USAGE_DIGITIZERS),                                                          \
    HID_LOGICAL_MAX16(0xfc, 0x03), ZMK_PTP_PHYS_MAX16(0xd6, 0x00),                                 \
    HID_REPORT_SIZE(0x10), HID_REPORT_COUNT(0x02),                                                 \
    HID_USAGE(0x48), HID_USAGE(0x49),                                                              \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),                \
    HID_PHYSICAL_MAX8(0x00), ZMK_PTP_UNIT_EXP(0x00), ZMK_PTP_UNIT16(0x00, 0x00),                   \
    HID_LOGICAL_MAX16(0xfb, 0x04), HID_REPORT_COUNT(0x01),                                         \
    HID_USAGE(0x30),                                                                               \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),                \
    ZMK_PTP_USAGE_PAGE16(0x00, 0xff), HID_LOGICAL_MAX8(0xff),                                      \
    HID_REPORT_SIZE(0x08), HID_REPORT_COUNT(0x06),                                                 \
    HID_USAGE(0x02), HID_USAGE(0x03), HID_USAGE(0x04),                                             \
    HID_USAGE(0x05), HID_USAGE(0x06), HID_USAGE(0x07),                                             \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),                \
    HID_REPORT_SIZE(0x10), HID_REPORT_COUNT(0x01),
#define ZMK_PTP_MECH_FORCE_0
#define ZMK_PTP_MECH_FORCE_1                                                                       \
    ZMK_PTP_USAGE_PAGE16(0x00, 0x20), HID_USAGE16(0x94, 0x04),                                     \
    HID_LOGICAL_MAX16(0xfb, 0x04), HID_REPORT_SIZE(0x10), HID_REPORT_COUNT(0x01),                  \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),

#define ZMK_PTP_CAT(a, b) a##b
#define ZMK_PTP_CAT2(a, b) ZMK_PTP_CAT(a, b)
#define ZMK_PTP_FINGER_EXTRAS(x) ZMK_PTP_CAT2(ZMK_PTP_FINGER_EXTRAS_, x)
#define ZMK_PTP_MECH_FORCE(x) ZMK_PTP_CAT2(ZMK_PTP_MECH_FORCE_, x)

#define ZMK_PTP_FINGER_COLLECTION(lxmax, lymax, px, py, extras)                                    \
    HID_USAGE(HID_USAGE_DIGITIZERS_FINGER),                                                        \
    HID_COLLECTION(HID_COLLECTION_LOGICAL),                                                        \
    HID_LOGICAL_MIN8(0x00), HID_LOGICAL_MAX8(0x01),                                                \
    HID_USAGE(HID_USAGE_DIGITIZERS_TOUCH_VALID),                                                   \
    HID_USAGE(HID_USAGE_DIGITIZERS_TIP_SWITCH),                                                    \
    HID_REPORT_SIZE(0x01), HID_REPORT_COUNT(0x02),                                                 \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),                \
    HID_REPORT_COUNT(0x06),                                                                        \
    HID_INPUT(ZMK_HID_MAIN_VAL_CONST | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),               \
    HID_LOGICAL_MAX8(0xff), HID_REPORT_SIZE(0x08), HID_REPORT_COUNT(0x01),                         \
    HID_USAGE(HID_USAGE_DIGITIZERS_CONTACT_IDENTIFIER),                                            \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),                \
    HID_USAGE_PAGE(HID_USAGE_GD),                                                                  \
    HID_LOGICAL_MAX16(ZMK_PTP_B0(lxmax), ZMK_PTP_B1(lxmax)), HID_REPORT_SIZE(0x10),                \
    ZMK_PTP_UNIT_EXP(0x0e), ZMK_PTP_UNIT16(0x11, 0x00),                                            \
    HID_USAGE(HID_USAGE_GD_X), HID_PHYSICAL_MIN8(0x00),                                            \
    ZMK_PTP_PHYS_MAX16(ZMK_PTP_B0(px), ZMK_PTP_B1(px)), HID_REPORT_COUNT(0x01),                    \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),                \
    HID_USAGE(HID_USAGE_GD_Y),                                                                     \
    HID_LOGICAL_MAX16(ZMK_PTP_B0(lymax), ZMK_PTP_B1(lymax)),                                       \
    ZMK_PTP_PHYS_MAX16(ZMK_PTP_B0(py), ZMK_PTP_B1(py)),                                            \
    HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),                \
    HID_END_COLLECTION,

/* Five finger collections are emitted; contact_max is the
 * declared Contact Count Maximum value used in the capabilities report. */
#define ZMK_HID_PTP_REPORT_DESC(report_id, usage, contact_max, lxmax, lymax, px, py, buttons,      \
                                   caps_id, hqa_id, input_mode_id, func_id)                        \
    {                                                                                              \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS), HID_USAGE(usage),                                    \
        HID_COLLECTION(HID_COLLECTION_APPLICATION), HID_REPORT_ID(report_id),                      \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS),                                                      \
        ZMK_PTP_FINGER_COLLECTION(lxmax, lymax, px, py, extras)                                    \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS),                                                      \
        ZMK_PTP_FINGER_COLLECTION(lxmax, lymax, px, py, extras)                                    \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS),                                                      \
        ZMK_PTP_FINGER_COLLECTION(lxmax, lymax, px, py, extras)                                    \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS),                                                      \
        ZMK_PTP_FINGER_COLLECTION(lxmax, lymax, px, py, extras)                                    \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS),                                                      \
        ZMK_PTP_FINGER_COLLECTION(lxmax, lymax, px, py, extras)                                    \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS), ZMK_PTP_UNIT_EXP(0x0c), ZMK_PTP_UNIT16(0x01, 0x10),  \
        ZMK_PTP_PHYS_MAX32(0xff, 0xff, 0x00, 0x00), HID_LOGICAL_MAX32(0xff, 0xff, 0x00, 0x00),     \
        HID_REPORT_SIZE(0x10), HID_REPORT_COUNT(0x01), HID_USAGE(0x56),                            \
        HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),            \
        HID_USAGE(0x54), HID_LOGICAL_MAX8(0x7f), HID_REPORT_SIZE(0x08),                            \
        HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),            \
        HID_USAGE_PAGE(HID_USAGE_BUTTON), HID_USAGE_MIN8(0x01), HID_USAGE_MAX8(buttons),           \
        HID_LOGICAL_MAX8(0x01), HID_REPORT_SIZE(0x01), HID_REPORT_COUNT(buttons),                  \
        HID_INPUT(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),            \
        HID_REPORT_COUNT(0x08 - buttons),                                                          \
        HID_INPUT(ZMK_HID_MAIN_VAL_CONST | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),           \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS), HID_REPORT_ID(caps_id), HID_USAGE(0x55),             \
        HID_USAGE(0x59), HID_LOGICAL_MAX8(0x0f), HID_REPORT_SIZE(0x04), HID_REPORT_COUNT(0x02),    \
        HID_FEATURE(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),          \
        ZMK_PTP_USAGE_PAGE16(0x00, 0xff), HID_REPORT_ID(hqa_id), HID_USAGE(0xC5),                  \
        HID_LOGICAL_MAX8(0xff), HID_REPORT_SIZE(0x08), ZMK_PTP_REPORT_COUNT16(0x00, 0x01),         \
        HID_FEATURE(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),          \
        HID_END_COLLECTION,                                                                        \
        /* Configuration collection: host selects input mode and switches. */                      \
        HID_USAGE_PAGE(HID_USAGE_DIGITIZERS), HID_USAGE(HID_USAGE_DIGITIZERS_DEVICE_CONFIGURATION),\
        HID_COLLECTION(HID_COLLECTION_APPLICATION),                                                \
        HID_REPORT_ID(input_mode_id), HID_USAGE(HID_USAGE_DIGITIZERS_FINGER),                      \
        HID_COLLECTION(HID_COLLECTION_LOGICAL),                                                    \
        HID_USAGE(0x52), HID_LOGICAL_MIN8(0x00), HID_LOGICAL_MAX8(0x0a),                           \
        HID_REPORT_SIZE(0x08), HID_REPORT_COUNT(0x01),                                             \
        HID_FEATURE(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),          \
        HID_END_COLLECTION,                                                                        \
        HID_COLLECTION(HID_COLLECTION_PHYSICAL), HID_REPORT_ID(func_id),                           \
        HID_USAGE(0x57), HID_USAGE(0x58), HID_LOGICAL_MAX8(0x01),                                  \
        HID_REPORT_SIZE(0x01), HID_REPORT_COUNT(0x02),                                             \
        HID_FEATURE(ZMK_HID_MAIN_VAL_DATA | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),          \
        HID_REPORT_COUNT(0x06),                                                                    \
        HID_FEATURE(ZMK_HID_MAIN_VAL_CONST | ZMK_HID_MAIN_VAL_VAR | ZMK_HID_MAIN_VAL_ABS),         \
        HID_END_COLLECTION,                                                                        \
        HID_END_COLLECTION,                                                                        \
    }
// clang-format on
