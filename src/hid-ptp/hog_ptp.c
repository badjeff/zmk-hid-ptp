/*
 * Copyright (c) 2026 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_hid_ptp

#include <string.h>

#include <zephyr/settings/settings.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>

#include <zmk/ble.h>
#include <zmk/endpoints_types.h>
#include <zmk/hog.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(hid_ptp, CONFIG_ZMK_HID_PTP_LOG_LEVEL);

#include <zmk/hid-ptp/hid.h>
#include <zmk/hid-ptp/hid_ptp.h>
#include <zmk/hid-ptp/hog_ptp.h>

#if IS_ENABLED(CONFIG_ZMK_HID_PTP) && IS_ENABLED(CONFIG_ZMK_BLE)

enum { HIDS_REMOTE_WAKE = BIT(0), HIDS_NORMALLY_CONNECTABLE = BIT(1) };

struct hids_info {
    uint16_t version;
    uint8_t code;
    uint8_t flags;
} __packed;

struct hids_report {
    uint8_t id;
    uint8_t type;
} __packed;

enum { HIDS_INPUT = 0x01, HIDS_OUTPUT = 0x02, HIDS_FEATURE = 0x03 };

struct zmk_hog_report_map {
    const uint8_t *data;
    size_t len;
};

struct zmk_hog_ptp_state {
    const struct zmk_hid_ptp_instance *inst;
    const struct bt_gatt_attr *input_attr;
    struct k_work_delayable work;
    struct k_spinlock lock;
    uint8_t pending[128]; /* latest report copy */
    size_t pending_len;
    bool pending_ready;
    int64_t last_notify;
    uint8_t ctrl_point;
};

static struct hids_info info = {
    .version = 0,
    .code = 0,
    .flags = HIDS_NORMALLY_CONNECTABLE | HIDS_REMOTE_WAKE,
};

static ssize_t read_hids_info(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                              uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, attr->user_data,
                             sizeof(struct hids_info));
}

static ssize_t read_hids_report_ref(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                    void *buf, uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, attr->user_data,
                             sizeof(struct hids_report));
}

static ssize_t read_hids_report_map(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                    void *buf, uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    const struct zmk_hog_report_map *map = attr->user_data;
    return bt_gatt_attr_read(conn, attr, buf, len, offset, map->data, map->len);
}

static ssize_t read_ptp_hids_input_report(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                          void *buf, uint16_t len, uint16_t offset) {
    ARG_UNUSED(conn);
    const struct zmk_hog_ptp_state *state = attr->user_data;
    size_t sz = 0;
    uint8_t *report = state == NULL ? NULL : zmk_hid_ptp_report_data(state->inst, &sz);
    if (report == NULL) {
        return 0;
    }
    return bt_gatt_attr_read(conn, attr, buf, len, offset, report, sz);
}

static void input_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value) {
    ARG_UNUSED(attr);
    ARG_UNUSED(value);
}

static ssize_t write_ctrl_point(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                const void *buf, uint16_t len, uint16_t offset, uint8_t flags) {
    ARG_UNUSED(conn);
    ARG_UNUSED(flags);
    uint8_t *value = attr->user_data;
    if (offset + len > sizeof(*value)) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    memcpy(value + offset, buf, len);
    return len;
}

struct zmk_hog_ptp_feature {
    const struct zmk_hid_ptp_instance *inst;
    uint8_t report_id;
};

static ssize_t read_feature_report(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                                   uint16_t len, uint16_t offset) {
    const struct zmk_hog_ptp_feature *feature = attr->user_data;
    const struct zmk_hid_ptp_config *cfg = feature->inst->config;
    static uint8_t hqa[1 + 256];
    uint8_t caps[2];
    uint8_t mode[2];
    uint8_t switches[2];
    uint8_t *data;
    size_t size;

    if (feature->report_id == cfg->caps_report_id) {
        caps[0] = cfg->caps_report_id;
        caps[1] = cfg->contact_count_max & 0x0f;
        data = caps;
        size = sizeof(caps);
    } else if (feature->report_id == cfg->hqa_report_id) {
        hqa[0] = cfg->hqa_report_id;
        data = hqa;
        size = sizeof(hqa);
    } else if (feature->report_id == cfg->input_mode_report_id) {
        mode[0] = cfg->input_mode_report_id;
        mode[1] = zmk_hid_ptp_input_mode_get(feature->inst);
        data = mode;
        size = sizeof(mode);
    } else if (feature->report_id == cfg->function_switch_report_id) {
        switches[0] = cfg->function_switch_report_id;
        switches[1] = zmk_hid_ptp_function_switch_get(feature->inst);
        data = switches;
        size = sizeof(switches);
    } else {
        return 0;
    }
    return bt_gatt_attr_read(conn, attr, buf, len, offset, data, size);
}

static ssize_t write_feature_report(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                    const void *buf, uint16_t len, uint16_t offset, uint8_t flags) {
    ARG_UNUSED(conn);
    ARG_UNUSED(flags);
    const struct zmk_hog_ptp_feature *feature = attr->user_data;
    const struct zmk_hid_ptp_config *cfg = feature->inst->config;
    const uint8_t *bytes = buf;
    uint8_t value;

    if (offset != 0 || len == 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    /* Accept both [report ID, value] and bare [value] payloads. */
    value = (len >= 2 && bytes[0] == feature->report_id) ? bytes[1] : bytes[0];

    if (feature->report_id == cfg->input_mode_report_id) {
        zmk_hid_ptp_input_mode_set(feature->inst, value);
        LOG_DBG("BLE SET_FEATURE input_mode=0x%02X ready=%d", value,
                zmk_hid_ptp_host_ready(feature->inst));
    } else if (feature->report_id == cfg->function_switch_report_id) {
        zmk_hid_ptp_function_switch_set(feature->inst, value);
    } else {
        return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
    }
    return len;
}

static struct bt_conn *destination_connection(void) {
    bt_addr_le_t *addr = zmk_ble_active_profile_addr();
    if (!bt_addr_le_cmp(addr, BT_ADDR_LE_ANY)) {
        LOG_WRN("PTP: no active address");
        return NULL;
    }
    struct bt_conn *conn = bt_conn_lookup_addr_le(BT_ID_DEFAULT, addr);
    if (conn == NULL) {
        LOG_WRN("PTP: not connected");
    }
    return conn;
}

#define HOG_NOTIFY_MIN_MS 100 /* 10 Hz: stay within the small BLE ATT buffer pool */

static void send_report_callback(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct zmk_hog_ptp_state *state = CONTAINER_OF(dwork, struct zmk_hog_ptp_state, work);
    int64_t now = k_uptime_get();
    int64_t elapsed = now - state->last_notify;

    if (elapsed < HOG_NOTIFY_MIN_MS) {
        k_work_reschedule(&state->work, K_MSEC(HOG_NOTIFY_MIN_MS - elapsed));
        return;
    }

    k_spinlock_key_t key = k_spin_lock(&state->lock);
    if (!state->pending_ready) {
        k_spin_unlock(&state->lock, key);
        return;
    }
    uint8_t data[128];
    size_t len = state->pending_len;
    memcpy(data, state->pending, len);
    state->pending_ready = false;
    k_spin_unlock(&state->lock, key);

    struct bt_conn *conn = destination_connection();
    if (conn == NULL || state->input_attr == NULL) {
        if (conn != NULL) {
            bt_conn_unref(conn);
        }
        return;
    }
    struct bt_gatt_notify_params params = {
        .attr = state->input_attr,
        .data = data,
        .len = len,
    };
    int err = bt_gatt_notify_cb(conn, &params);
    bt_conn_unref(conn);
    state->last_notify = k_uptime_get(); /* throttle even on failure */
    if (err != 0) {
        LOG_WRN("PTP HOG notify failed: %d", err);
    }
}

static int queue_report(struct zmk_hog_ptp_state *state, uint8_t *data, size_t len) {
    if (state == NULL || len > sizeof(state->pending)) {
        return -EINVAL;
    }
    /* IOHID prepends the report ID to HoG notification payloads, so the
     * report-ID byte already present in our HID report must be stripped. */
    const uint8_t *payload = data;
    size_t payload_len = len;
    if (payload_len > 0 && state->inst != NULL && payload[0] == state->inst->config->report_id) {
        payload++;
        payload_len--;
    }

    k_spinlock_key_t key = k_spin_lock(&state->lock);
    state->pending_len = payload_len;
    memcpy(state->pending, payload, payload_len);
    state->pending_ready = true;
    k_spin_unlock(&state->lock, key);

    int rc = k_work_submit(&state->work.work);
    return rc < 0 ? rc : 0; /* 1 means already pending, which is fine */
}

static void init_hog_state(struct zmk_hog_ptp_state *state,
                           const struct zmk_hid_ptp_instance *inst) {
    state->inst = inst;
    state->last_notify = k_uptime_get() - HOG_NOTIFY_MIN_MS;
    k_work_init_delayable(&state->work, send_report_callback);
}

#define DEFINE_HOG_INST(n)                                                                         \
    static const uint8_t ptp_hids_report_map_data_##n[] = ZMK_HID_PTP_REPORT_DESC(                 \
        DT_INST_PROP(n, report_id), DT_INST_PROP(n, usage), DT_INST_PROP(n, contact_count_max),    \
        DT_INST_PROP(n, logical_x_max), DT_INST_PROP(n, logical_y_max),                            \
        DT_INST_PROP(n, physical_x), DT_INST_PROP(n, physical_y), DT_INST_PROP(n, button_count),   \
        DT_INST_PROP(n, caps_report_id), DT_INST_PROP(n, hqa_report_id),                           \
        DT_INST_PROP(n, input_mode_report_id), DT_INST_PROP(n, function_switch_report_id));        \
    static struct zmk_hog_report_map ptp_hids_report_map_##n = {                                   \
        .data = ptp_hids_report_map_data_##n,                                                      \
        .len = sizeof(ptp_hids_report_map_data_##n),                                               \
    };                                                                                             \
    static struct hids_report ptp_hids_input_##n = {                                               \
        .id = DT_INST_PROP(n, report_id),                                                          \
        .type = HIDS_INPUT,                                                                        \
    };                                                                                             \
    static struct hids_report ptp_hids_caps_##n = {                                                \
        .id = DT_INST_PROP(n, caps_report_id),                                                     \
        .type = HIDS_FEATURE,                                                                      \
    };                                                                                             \
    static struct hids_report ptp_hids_hqa_##n = {                                                 \
        .id = DT_INST_PROP(n, hqa_report_id),                                                      \
        .type = HIDS_FEATURE,                                                                      \
    };                                                                                             \
    static struct hids_report ptp_hids_mode_##n = {                                                \
        .id = DT_INST_PROP(n, input_mode_report_id),                                               \
        .type = HIDS_FEATURE,                                                                      \
    };                                                                                             \
    static struct hids_report ptp_hids_switch_##n = {                                              \
        .id = DT_INST_PROP(n, function_switch_report_id),                                          \
        .type = HIDS_FEATURE,                                                                      \
    };                                                                                             \
    static struct zmk_hog_ptp_feature ptp_feature_caps_##n = {                                     \
        .report_id = DT_INST_PROP(n, caps_report_id),                                              \
    };                                                                                             \
    static struct zmk_hog_ptp_feature ptp_feature_hqa_##n = {                                      \
        .report_id = DT_INST_PROP(n, hqa_report_id),                                               \
    };                                                                                             \
    static struct zmk_hog_ptp_feature ptp_feature_mode_##n = {                                     \
        .report_id = DT_INST_PROP(n, input_mode_report_id),                                        \
    };                                                                                             \
    static struct zmk_hog_ptp_feature ptp_feature_switch_##n = {                                   \
        .report_id = DT_INST_PROP(n, function_switch_report_id),                                   \
    };                                                                                             \
    static struct zmk_hog_ptp_state ptp_hog_state_##n;                                             \
    BT_GATT_SERVICE_DEFINE(                                                                        \
        ptp_hog_svc_##n, BT_GATT_PRIMARY_SERVICE(BT_UUID_HIDS),                                    \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_INFO, BT_GATT_CHRC_READ, BT_GATT_PERM_READ,            \
                               read_hids_info, NULL, &info),                                       \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT_MAP, BT_GATT_CHRC_READ,                         \
                               BT_GATT_PERM_READ_ENCRYPT, read_hids_report_map, NULL,              \
                               &ptp_hids_report_map_##n),                                          \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,       \
                               BT_GATT_PERM_READ_ENCRYPT, read_ptp_hids_input_report, NULL,        \
                               &ptp_hog_state_##n),                                                \
        BT_GATT_CCC(input_ccc_changed, BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),    \
        BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ_ENCRYPT,                     \
                           read_hids_report_ref, NULL, &ptp_hids_input_##n),                       \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ, BT_GATT_PERM_READ,          \
                               read_feature_report, NULL, &ptp_feature_caps_##n),                  \
        BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ, read_hids_report_ref, NULL, \
                           &ptp_hids_caps_##n),                                                    \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ, BT_GATT_PERM_READ,          \
                               read_feature_report, NULL, &ptp_feature_hqa_##n),                   \
        BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ, read_hids_report_ref, NULL, \
                           &ptp_hids_hqa_##n),                                                     \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,        \
                               BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, read_feature_report,        \
                               write_feature_report, &ptp_feature_mode_##n),                       \
        BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ, read_hids_report_ref, NULL, \
                           &ptp_hids_mode_##n),                                                    \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_REPORT, BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,        \
                               BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, read_feature_report,        \
                               write_feature_report, &ptp_feature_switch_##n),                     \
        BT_GATT_DESCRIPTOR(BT_UUID_HIDS_REPORT_REF, BT_GATT_PERM_READ, read_hids_report_ref, NULL, \
                           &ptp_hids_switch_##n),                                                  \
        BT_GATT_CHARACTERISTIC(BT_UUID_HIDS_CTRL_POINT, BT_GATT_CHRC_WRITE_WITHOUT_RESP,           \
                               BT_GATT_PERM_WRITE, NULL, write_ctrl_point,                         \
                               &ptp_hog_state_##n.ctrl_point));

#define SET_INPUT_ATTR(n)                                                                          \
    for (size_t i = 0; i < ptp_hog_svc_##n.attr_count; i++) {                                      \
        if (ptp_hog_svc_##n.attrs[i].read == read_ptp_hids_input_report) {                         \
            /* i is the value attribute; i-1 is the characteristic declaration. */                 \
            ptp_hog_state_##n.input_attr = &ptp_hog_svc_##n.attrs[i];                              \
        }                                                                                          \
    }

#define INIT_HOG_INST(n)                                                                           \
    do {                                                                                           \
        const struct zmk_hid_ptp_instance *inst = zmk_hid_ptp_instance_get(DT_INST_REG_ADDR(n));   \
        init_hog_state(&ptp_hog_state_##n, inst);                                                  \
        ptp_feature_caps_##n.inst = inst;                                                          \
        ptp_feature_hqa_##n.inst = inst;                                                           \
        ptp_feature_mode_##n.inst = inst;                                                          \
        ptp_feature_switch_##n.inst = inst;                                                        \
        SET_INPUT_ATTR(n)                                                                          \
    } while (0);

#define SEND_HOG_INST(n)                                                                           \
    if (inst == zmk_hid_ptp_instance_get(DT_INST_REG_ADDR(n))) {                                   \
        return queue_report(&ptp_hog_state_##n, data, len);                                        \
    }

DT_INST_FOREACH_STATUS_OKAY(DEFINE_HOG_INST)

int zmk_hog_send_ptp_report_to(const struct zmk_hid_ptp_instance *inst, uint8_t *data, size_t len) {
    if (inst == NULL || data == NULL) {
        return -EINVAL;
    }
    DT_INST_FOREACH_STATUS_OKAY(SEND_HOG_INST)
    return -ENODEV;
}

static int zmk_hog_init(void) {
    DT_INST_FOREACH_STATUS_OKAY(INIT_HOG_INST)
    return 0;
}

SYS_INIT(zmk_hog_init, APPLICATION, CONFIG_ZMK_BLE_INIT_PRIORITY);

#endif /* CONFIG_ZMK_HID_PTP && CONFIG_ZMK_BLE */
