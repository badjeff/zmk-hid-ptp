# Copyright (c) 2026 The ZMK Contributors
#
# SPDX-License-Identifier: MIT

zephyr_library()

if ((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

  if (CONFIG_ZMK_HID_PTP)
    zephyr_library_sources_ifdef(CONFIG_ZMK_BEHAVIOR_HID_PTP_KEY_PRESS src/behaviors/behavior_hid_ptp_key_press.c)
    zephyr_library_sources_ifdef(CONFIG_ZMK_INPUT_PROCESSOR_FWD_TO_HID_PTP src/behaviors/input_processor_fwd_to_hid_ptp.c)
  endif()

  zephyr_library_sources_ifdef(CONFIG_ZMK_HID_PTP src/hid-ptp/endpoints_ptp.c)
  zephyr_library_sources_ifdef(CONFIG_ZMK_HID_PTP src/hid-ptp/hid_ptp.c)


  if (CONFIG_ZMK_USB)
    zephyr_library_sources_ifdef(CONFIG_ZMK_HID_PTP src/hid-ptp/usb_hid_ptp.c)
  endif()

  if (CONFIG_ZMK_BLE)
    zephyr_library_sources_ifdef(CONFIG_ZMK_HID_PTP src/hid-ptp/hog_ptp.c)
  endif()

  zephyr_include_directories(include)
  zephyr_include_directories(${APPLICATION_SOURCE_DIR}/include)

endif()
