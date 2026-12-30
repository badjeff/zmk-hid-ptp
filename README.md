# HID Precision Touchpad for ZMK

This module adds a Windows Precision Touchpad (PTP) HID Usage Page to ZMK.

## What it does

It adds a new isolated secondary PTP HID Usage page to ZMK.
- Adds a Digitizer/Touch Pad HID interface that Windows binds as a Precision
  Touchpad; the OS gesture engine drives cursor, tap and scroll.
- Converts per-slot absolute touch reports (`MT_SLOT` / `ABS_X` / `ABS_Y` /
  `ABS_Z`) into standard 5-contact PTP input reports with Contact ID, Tip,
  Confidence, X/Y, Scan Time, Contact Count and buttons.
- Multiple touchpads can feed one instance: `mt-slot-offset` remaps a second
  two-slot device to contacts 2/3, with shared contact state so no stale
  contacts leak between hands.
- Stays out of the way until the host says it's ready, then takes over and
  starts reporting touches to it.
- Built as a sandbox for custom HID descriptors, without modifying the ZMK tree.

## What peripheral it supports

This module had been tested with [bdm-020-touchpad-zephyr-module](https://github.com/badjeff/bdm-020-touchpad-zephyr-module), a Zephyr input driver for the maXTouch touchpad found in the PlayStation 5 DualSense BDM-020 controller. Other digitizer drivers output `INPUT_ABS_MT_SLOT` / `INPUT_ABS_X` / `INPUT_ABS_Y` / `INPUT_ABS_Z` absolute input reports code should work too.

## Installation

Include this project in your ZMK's west manifest in `config/west.yml`:

```yaml
manifest:
  ...
  projects:
    ...
    - name: zmk-hid-ptp
      remote: badjeff
      revision: main
    ...
```

Enable the config in your `<shield>.conf` (see Kconfig for all options):

```conf
# Zephyr Config
CONFIG_USB_DEVICE_HID=y

# ZMK uses HID_0 for the keyboard, so this module takes HID_1
# (see hid-binding-num on the DT node below).
CONFIG_USB_HID_DEVICE_COUNT=2

# ZMK_HID_PTP is enabled automatically by the zmk,hid-ptp DT node;
# no explicit Kconfig enable is needed. Only logging is optional:

# Enable logging
CONFIG_ZMK_HID_PTP_LOG_LEVEL_DBG=y
```

USB VID/PID are ZMK-level Kconfig symbols (`CONFIG_USB_DEVICE_VID` /
`CONFIG_USB_DEVICE_PID`), not properties of this HID instance. Changing them
changes the identity of the whole USB device.

## How it actually works

This module only converts input subsystem events into HID input reports. See the
sparklite setup below: the touchpad driver feeds the PTP forwarder directly;
the gesture processor is bypassed so the host owns gesture recognition.

```keymap
/ {
        /* Raw absolute touch events go straight to the PTP HID. */
        mxt144u_abs_il: mxt144u_abs_il {
                compatible = "zmk,input-listener";
                device = <&mxt144u>;
                input-processors = <&zip_fwd_to_hid_ptp>;
        };

        /* One HID instance per digitizer. */
        hid_digitizers {
                #address-cells = <1>;
                #size-cells = <0>;

                hid_ptp@0 {
                        compatible = "zmk,hid-ptp";
                        status = "okay";
                        reg = <0>;
                        hid-binding-num = <1>;
                        report-id = <1>;
                        input-mode-report-id = <8>; /* PTP spec Input Mode */
                        contact-count-max = <5>;    /* declared, not necessarily reported */
                        logical-x-max = <1919>;     /* mXT144U raw range */
                        logical-y-max = <1079>;
                        physical-x = <520>;         /* 52 mm, in 0.01 cm */
                        physical-y = <230>;         /* 23 mm, in 0.01 cm */
                        keepalive-interval-ms = <2000>; /* Windows-only; default 0, disabled */
                };
        };

        zip_fwd_to_hid_ptp: zip_forward_fwd_to_hid_ptp {
                compatible = "zmk,input-processor-fwd-to-hid-ptp";
                #input-processor-cells = <0>;
                hid-reg = <0>;
        };

        /* Buttons are carried in the same PTP input report. */
        hid_ptp_kp_il {
                compatible = "zmk,input-listener";
                device = <&hid_ptp_kp>;
                input-processors = <&zip_fwd_to_hid_ptp>;
        };
};
```

`#include <behaviors/behavior_hid_ptp_key_press.dtsi>` provides `&hid_ptp_kp`.
Bind `&hid_ptp_kp 0` / `&hid_ptp_kp 1` for left / right click.

The descriptor follows the PTP wire contract: Digitizer/Touch Pad TLC, finger
logical collections with 8-bit Contact ID, X/Y with Physical Max + Unit (cm),
Scan Time (100 us ticks), Contact Count and buttons, plus the Device
Capabilities, PTPHQA and Input Mode / switch feature reports.

## Multiple instances

Each `zmk,hid-ptp` node declares one HID digitizer interface. Its `reg` is the
instance identity; input processors select it with a matching `hid-reg`.
`hid-binding-num` selects the `HID_<n>` USB device. `report-id`, `usage`,
`contact-count-max`, `logical-x-max`, `logical-y-max`, `physical-x`,
`physical-y`, `button-count` and `keepalive-interval-ms` define the instance.
All are per-instance, so one input point can feed several descriptors by
chaining input processors with `feed-forward`.

```keymap
/ {
        hid_digitizers {
                #address-cells = <1>;
                #size-cells = <0>;

                hid_ptp@0 {
                        compatible = "zmk,hid-ptp";
                        status = "okay";
                        reg = <0>;
                        hid-binding-num = <1>;
                        report-id = <1>;
                        /* ... other properties ... */
                };

                hid_ptp@1 {
                        compatible = "zmk,hid-ptp";
                        status = "okay";
                        reg = <1>;
                        hid-binding-num = <2>;
                        report-id = <1>;
                        /* ... other properties ... */
                };
        };

        hid_fwd_0: zip_fwd_0 {
                compatible = "zmk,input-processor-fwd-to-hid-ptp";
                #input-processor-cells = <0>;
                hid-reg = <0>;
                feed-forward; /* forward to &hid_fwd_1 */
        };
        hid_fwd_1: zip_fwd_1 {
                compatible = "zmk,input-processor-fwd-to-hid-ptp";
                #input-processor-cells = <0>;
                hid-reg = <1>;
        };
};
```

A second two-slot touchpad can feed the same instance as contacts 2/3 with
`mt-slot-offset = <2>` on its input processor:

```keymap
mxt144u_on_peripheral_abs_il: mxt144u_abs_il {
        compatible = "zmk,input-listener";
        device = <&mxt144u_on_peripheral>;
        input-processors = <&second_zip_fwd_to_hid_ptp>;
};
second_zip_fwd_to_hid_ptp: zip_fwd_bdm020_r {
        compatible = "zmk,input-processor-fwd-to-hid-ptp";
        #input-processor-cells = <0>;
        hid-reg = <0>;
        mt-slot-offset = <2>;
};
mxt144u_r_abs_il {
        compatible = "zmk,input-listener";
        device = <&mxt144u_r>;
        input-processors = <&second_zip_fwd_to_hid_ptp>;
};
```

Contact state and count are shared per HID instance, so both listeners emit a
merged 5-contact report without stale contacts from the other hand.

## Failover chain (`trans-until-host-ready`)

The PTP host handshake is a set of HID feature-report exchanges: the host first
reads Device Capabilities (`0x02`), PTPHQA (`0x03`) and Input Mode (`0x08`)
with GET_FEATURE, then writes Input Mode `0x03` and Function Switch `0x03`
with SET_FEATURE. That write is the host's "start sending PTP reports" signal;
nothing is reported before it.

Think of `trans-until-host-ready` as ZMK's `&trans` for input processors:
while the host handshake has not completed, the forwarder is **transparent** —
it passes every event straight through to the next processor and stays silent
on the PTP HID interface. Once the handshake completes, it stops being
transparent, consumes the events and talks to `zmk,hid-ptp` only. Losing the
host (USB disconnect / input-mode reset) makes it transparent again.

Set it on the forwarder so it can sit first in a chain ahead of a gesture
processor. Here `&zip_bdm020` is the gesture processor from
[zmk-input-processor-bdm-020-touchpad](https://github.com/badjeff/zmk-input-processor-bdm-020-touchpad);
it turns raw touch coordinates into cursor movement, scrolling and taps on the
mouse path.

```keymap
zip_fwd_to_hid_ptp: zip_forward_fwd_to_hid_ptp {
        compatible = "zmk,input-processor-fwd-to-hid-ptp";
        #input-processor-cells = <0>;
        hid-reg = <0>;
        trans-until-host-ready;
};

mxt144u_abs_il: mxt144u_abs_il {
        compatible = "zmk,input-listener";
        device = <&mxt144u>;
        input-processors = <&zip_fwd_to_hid_ptp>, <&zip_bdm020>;
};
```

Transparent phase: `&zip_bdm020` receives the raw events and drives the mouse
gesture path. Reporting phase: the forwarder consumes the events and the
gesture processor sees nothing. The switch is driven by SET_FEATURE Input Mode
`0x03` on the forwarder's `hid-reg`.

## License

MIT
