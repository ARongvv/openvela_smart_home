/**
 * smart_home icon constants.
 *
 * Source:  packages/demos/smart_home/res/icons/
 * Deploy:  /data/res/icons/  (via ROMFS or data partition)
 *
 * Icons can be LVGL built-in symbols or PNG filenames loaded at runtime via
 * lv_image_set_src() with file paths.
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

#include <lvgl/lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ── Navigation bar ────────────────────────────────────────── */
#define ICON_NAV_HOME        LV_SYMBOL_HOME
#define ICON_NAV_CHAT        "icon_nav_chat"
#define ICON_NAV_SETTINGS    LV_SYMBOL_SETTINGS

/* ── Device type indicators ────────────────────────────────── */
#define ICON_DEVICE_LIGHT    "icon_device_light"
#define ICON_DEVICE_AC       "icon_device_ac"
#define ICON_DEVICE_FAN      "icon_device_fan"
#define ICON_DEVICE_GENERIC  "icon_device_generic"

/* ── Room markers ──────────────────────────────────────────── */
#define ICON_ROOM_LIVING     "icon_room_living"
#define ICON_ROOM_BEDROOM    "icon_room_bedroom"

/* ── Action buttons ────────────────────────────────────────── */
#define ICON_ADD             LV_SYMBOL_PLUS
#define ICON_DELETE          "icon_delete"
#define ICON_BACK            "icon_back"
#define ICON_CANCEL          "icon_cancel"
#define ICON_TOGGLE          "icon_toggle"

/* ── Status badges ─────────────────────────────────────────── */
#define ICON_STATUS_OK       LV_SYMBOL_OK
#define ICON_STATUS_FAIL     LV_SYMBOL_CLOSE
#define ICON_LOADING         LV_SYMBOL_REFRESH
#define ICON_TOOL            LV_SYMBOL_SETTINGS

/* ── Sensor strip ──────────────────────────────────────────── */
#define ICON_TEMP            "icon_temp"
#define ICON_HUMIDITY        "icon_humidity"
#define ICON_SUN             "icon_sun"
#define ICON_DROP            "icon_drop"

/* ── Settings groups ───────────────────────────────────────── */
#define ICON_SETTING_AI      LV_SYMBOL_SETTINGS
#define ICON_WIFI            "icon_wifi"
#define ICON_LANGUAGE        "icon_language"

#ifdef __cplusplus
}
#endif
