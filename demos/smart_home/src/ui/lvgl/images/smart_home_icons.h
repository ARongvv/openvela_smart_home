/**
 * smart_home PNG icon filename constants.
 *
 * Source:  packages/demos/smart_home/res/icons/
 * Deploy:  /data/res/icons/  (via ROMFS or data partition)
 *
 * Icons are loaded at runtime via lv_image_set_src() with file paths.
 * No pre-conversion step required — LVGL PNG decoder handles them.
 *
 * HOW TO ADD A NEW ICON:
 *   1. Place the .png in res/icons/
 *   2. Add an ICON_xxx define below matching the filename (without .png)
 *   3. Deploy the .png to /data/res/icons/ on the target
 *   4. Use: smart_home_lvgl_icon_create(parent, ICON_xxx, w, h)
 *
 * Total: 25 icons, ~140 KB total
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* ── Navigation bar ────────────────────────────────────────── */
#define ICON_NAV_HOME        "icon_nav_home"
#define ICON_NAV_CHAT        "icon_nav_chat"
#define ICON_NAV_SETTINGS    "icon_nav_settings"

/* ── Device type indicators ────────────────────────────────── */
#define ICON_DEVICE_LIGHT    "icon_device_light"
#define ICON_DEVICE_AC       "icon_device_ac"
#define ICON_DEVICE_FAN      "icon_device_fan"
#define ICON_DEVICE_GENERIC  "icon_device_generic"

/* ── Room markers ──────────────────────────────────────────── */
#define ICON_ROOM_LIVING     "icon_room_living"
#define ICON_ROOM_BEDROOM    "icon_room_bedroom"

/* ── Action buttons ────────────────────────────────────────── */
#define ICON_ADD             "icon_add"
#define ICON_DELETE          "icon_delete"
#define ICON_BACK            "icon_back"
#define ICON_CANCEL          "icon_cancel"
#define ICON_TOGGLE          "icon_toggle"

/* ── Status badges ─────────────────────────────────────────── */
#define ICON_STATUS_OK       "icon_status_ok"
#define ICON_STATUS_FAIL     "icon_status_fail"
#define ICON_LOADING         "icon_loading"
#define ICON_TOOL            "icon_tool"

/* ── Sensor strip ──────────────────────────────────────────── */
#define ICON_TEMP            "icon_temp"
#define ICON_HUMIDITY        "icon_humidity"
#define ICON_SUN             "icon_sun"
#define ICON_DROP            "icon_drop"

/* ── Settings groups ───────────────────────────────────────── */
#define ICON_SETTING_AI      "icon_setting_ai"
#define ICON_WIFI            "icon_wifi"
#define ICON_LANGUAGE        "icon_language"

#ifdef __cplusplus
}
#endif
