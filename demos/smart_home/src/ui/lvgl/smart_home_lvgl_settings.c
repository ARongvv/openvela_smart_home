/**
 * smart_home LVGL settings screen.
 */

#include "smart_home_lvgl_internal.h"
#include "images/smart_home_icons.h"
#include "../../config/smart_home_backends.h"
#include "../../net/smart_home_network.h"
#include "../../net/smart_home_wifi.h"
#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
#include "../../addons/smart_home_mcp_bridge.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void layout_settings_keyboard(smart_home_lvgl_t *ui, int visible)
{
    if (!ui || !ui->settings_keyboard) {
        return;
    }

    lv_obj_set_size(ui->settings_keyboard,
                    smart_home_lvgl_content_w(),
                    smart_home_lvgl_keyboard_h());
    lv_obj_align(ui->settings_keyboard,
                 LV_ALIGN_BOTTOM_MID,
                 0,
                 -SMART_HOME_NAV_H - SMART_HOME_NAV_BOTTOM_PAD - 8);

    if (visible) {
        lv_obj_clear_flag(ui->settings_keyboard, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ui->settings_keyboard, LV_OBJ_FLAG_HIDDEN);
    }
}

static void settings_input_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target(event);
    lv_event_code_t code = lv_event_get_code(event);

    if (!ui) {
        return;
    }

    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        if (ui->settings_keyboard && target) {
            lv_keyboard_set_textarea(ui->settings_keyboard, target);
        }
        layout_settings_keyboard(ui, 1);
    } else if (code == LV_EVENT_CANCEL || code == LV_EVENT_READY ||
               code == LV_EVENT_DEFOCUSED) {
        layout_settings_keyboard(ui, 0);
    }
}

static void settings_keyboard_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);

    if (code == LV_EVENT_CANCEL || code == LV_EVENT_READY) {
        layout_settings_keyboard(ui, 0);
    }
}

static lv_obj_t *create_settings_input(lv_obj_t *parent,
                                       smart_home_lvgl_t *ui,
                                       const char *title,
                                       const char *value,
                                       uint32_t max_length,
                                       int password)
{
    lv_obj_t *wrap;
    lv_obj_t *label;
    lv_obj_t *input;

    wrap = lv_obj_create(parent);
    lv_obj_remove_style_all(wrap);
    lv_obj_set_size(wrap, lv_pct(100), smart_home_lvgl_compact() ? 54 : 58);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(wrap, 4, 0);

    label = smart_home_lvgl_label_create(wrap,
                                         title,
                                         SMART_HOME_UI_COLOR_TEXT_SECONDARY,
                                         12);
    lv_obj_set_width(label, lv_pct(100));

    input = lv_textarea_create(wrap);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_text(input, value ? value : "");
    lv_textarea_set_max_length(input, max_length);
    if (password) {
        lv_textarea_set_password_mode(input, true);
    }

    lv_obj_set_size(input, lv_pct(100), 32);
    lv_obj_set_style_text_font(input, smart_home_lvgl_font(12), 0);
    lv_obj_set_style_text_color(input, SMART_HOME_UI_COLOR_TEXT_PRIMARY, 0);
    lv_obj_set_style_bg_color(input, SMART_HOME_UI_COLOR_SURFACE_SOFT, 0);
    lv_obj_set_style_bg_opa(input, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(input, 1, 0);
    lv_obj_set_style_border_color(input, SMART_HOME_UI_COLOR_BORDER, 0);
    lv_obj_set_style_radius(input, 6, 0);
    lv_obj_add_event_cb(input, settings_input_event, LV_EVENT_ALL, ui);

    return input;
}

static void copy_textarea(char *dst, size_t dst_size, lv_obj_t *textarea)
{
    const char *text;

    if (!dst || dst_size == 0u) {
        return;
    }

    dst[0] = '\0';
    if (!textarea) {
        return;
    }

    text = lv_textarea_get_text(textarea);
    if (text) {
        strncpy(dst, text, dst_size - 1u);
        dst[dst_size - 1u] = '\0';
    }
}

static void set_settings_status(smart_home_lvgl_t *ui,
                                const char *text,
                                lv_color_t color)
{
    if (!ui || !ui->settings_status_label) {
        return;
    }

    lv_label_set_text(ui->settings_status_label, text ? text : "");
    lv_obj_set_style_text_color(ui->settings_status_label, color, 0);
}

static void set_textarea_uint(lv_obj_t *textarea, uint32_t value)
{
    char text[16];

    if (!textarea) {
        return;
    }

    snprintf(text, sizeof(text), "%lu", (unsigned long)value);
    lv_textarea_set_text(textarea, text);
}

static void model_api_toggle_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);

    if (lv_event_get_code(event) != LV_EVENT_CLICKED ||
        !ui || !ui->settings_model_api_body) {
        return;
    }

    if (lv_obj_has_flag(ui->settings_model_api_body, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(ui->settings_model_api_body, LV_OBJ_FLAG_HIDDEN);
        if (ui->settings_model_api_toggle) {
            lv_label_set_text(ui->settings_model_api_toggle, "-");
        }
    } else {
        lv_obj_add_flag(ui->settings_model_api_body, LV_OBJ_FLAG_HIDDEN);
        if (ui->settings_model_api_toggle) {
            lv_label_set_text(ui->settings_model_api_toggle, "+");
        }
    }
}

static void tool_access_toggle_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);

    if (lv_event_get_code(event) != LV_EVENT_CLICKED ||
        !ui || !ui->settings_tool_access_body) {
        return;
    }

    if (lv_obj_has_flag(ui->settings_tool_access_body, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(ui->settings_tool_access_body, LV_OBJ_FLAG_HIDDEN);
        if (ui->settings_tool_access_toggle) {
            lv_label_set_text(ui->settings_tool_access_toggle, "-");
        }
    } else {
        lv_obj_add_flag(ui->settings_tool_access_body, LV_OBJ_FLAG_HIDDEN);
        if (ui->settings_tool_access_toggle) {
            lv_label_set_text(ui->settings_tool_access_toggle, "+");
        }
    }
}

static void system_status_toggle_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);

    if (lv_event_get_code(event) != LV_EVENT_CLICKED ||
        !ui || !ui->settings_system_status_body) {
        return;
    }

    if (lv_obj_has_flag(ui->settings_system_status_body, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_clear_flag(ui->settings_system_status_body, LV_OBJ_FLAG_HIDDEN);
        if (ui->settings_system_status_toggle) {
            lv_label_set_text(ui->settings_system_status_toggle, "-");
        }
    } else {
        lv_obj_add_flag(ui->settings_system_status_body, LV_OBJ_FLAG_HIDDEN);
        if (ui->settings_system_status_toggle) {
            lv_label_set_text(ui->settings_system_status_toggle, "+");
        }
    }
}

#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
static void mcp_discover_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);
    int ret;

    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !ui || !ui->app
        || !ui->app->mcp_bridge) {
        return;
    }

    ret = smart_home_mcp_bridge_request_discover(ui->app->mcp_bridge);
    if (ret == AGENT_OK) {
        set_settings_status(ui,
                            "MCP discovery requested.",
                            SMART_HOME_UI_COLOR_TEXT_SECONDARY);
    } else if (ret == AGENT_ERROR_BUSY) {
        set_settings_status(ui,
                            "MCP discovery is already running.",
                            SMART_HOME_UI_COLOR_WARNING);
    } else {
        char message[64];

        snprintf(message, sizeof(message), "MCP discovery request failed (%d).", ret);
        set_settings_status(ui, message, SMART_HOME_UI_COLOR_DANGER);
    }
}
#endif

static void sync_tool_switch(smart_home_lvgl_t *ui, size_t index)
{
    const smart_home_tool_access_item_t *item;
    int enabled = 0;

    if (!ui || index >= SMART_HOME_TOOL_ACCESS_MAX ||
        !ui->settings_tool_switches[index]) {
        return;
    }

    item = smart_home_agent_tool_access_get(index);
    if (!item || !ui->app ||
        smart_home_agent_app_is_tool_enabled(ui->app,
                                             item->name,
                                             &enabled) != AGENT_OK) {
        lv_obj_clear_state(ui->settings_tool_switches[index],
                           LV_STATE_CHECKED);
        return;
    }

    if (enabled) {
        lv_obj_add_state(ui->settings_tool_switches[index],
                         LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(ui->settings_tool_switches[index],
                           LV_STATE_CHECKED);
    }
}

static int tool_switch_index_for_target(smart_home_lvgl_t *ui,
                                        lv_obj_t *target)
{
    size_t count;
    size_t i;

    if (!ui || !target) {
        return -1;
    }

    count = smart_home_agent_tool_access_count();
    if (count > SMART_HOME_TOOL_ACCESS_MAX) {
        count = SMART_HOME_TOOL_ACCESS_MAX;
    }

    for (i = 0; i < count; i++) {
        if (ui->settings_tool_switches[i] == target) {
            return (int)i;
        }
    }

    return -1;
}

static void tool_switch_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target(event);
    const smart_home_tool_access_item_t *item;
    char message[96];
    int enabled;
    int index;
    int ret;

    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED || !ui || !target) {
        return;
    }

    index = tool_switch_index_for_target(ui, target);
    if (index < 0) {
        return;
    }

    item = smart_home_agent_tool_access_get((size_t)index);
    if (!item) {
        return;
    }

    if (ui->request_inflight) {
        sync_tool_switch(ui, (size_t)index);
        set_settings_status(ui,
                            "Wait for the current request to finish.",
                            SMART_HOME_UI_COLOR_WARNING);
        return;
    }

    enabled = lv_obj_has_state(target, LV_STATE_CHECKED) ? 1 : 0;
    ret = smart_home_agent_app_set_tool_enabled(ui->app,
                                                item->name,
                                                enabled);
    if (ret != AGENT_OK) {
        sync_tool_switch(ui, (size_t)index);
        snprintf(message, sizeof(message), "Tool update failed: %d", ret);
        set_settings_status(ui, message, SMART_HOME_UI_COLOR_DANGER);
        return;
    }

    snprintf(message,
             sizeof(message),
             "%s %s.",
             item->label,
             enabled ? "enabled" : "disabled");
    set_settings_status(ui, message, SMART_HOME_UI_COLOR_SUCCESS);
}

static void backend_dropdown_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);
    const smart_home_llm_backend_preset_t *preset;
    int selected;

    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED ||
        !ui || !ui->settings_backend_dd) {
        return;
    }

    selected = (int)lv_dropdown_get_selected(ui->settings_backend_dd);
    preset = smart_home_llm_backend_get((size_t)selected);
    if (!preset) {
        return;
    }

    if ((preset->flags & SMART_HOME_LLM_FLAG_CUSTOM) == 0u) {
        lv_textarea_set_text(ui->settings_host_input, preset->host);
        lv_textarea_set_text(ui->settings_path_input, preset->path);
        lv_textarea_set_text(ui->settings_port_input, preset->port);
        lv_textarea_set_text(ui->settings_model_input, preset->default_model);
        set_textarea_uint(ui->settings_timeout_input,
                          preset->default_timeout_ms);
        set_settings_status(ui,
                            "Backend preset selected. API key is unchanged.",
                            SMART_HOME_UI_COLOR_TEXT_MUTED);
    } else {
        const char *port = lv_textarea_get_text(ui->settings_port_input);
        if (!port || !port[0]) {
            lv_textarea_set_text(ui->settings_port_input, preset->port);
        }
        set_settings_status(ui,
                            "Custom backend: edit host, path, port and model.",
                            SMART_HOME_UI_COLOR_TEXT_MUTED);
    }
}

static void apply_settings_event(lv_event_t *event)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)lv_event_get_user_data(event);
    smart_home_model_config_t config;
    const smart_home_llm_backend_preset_t *preset;
    const char *timeout_text;
    const char *max_tokens_text;
    int timeout_ms;
    int max_tokens;
    int selected;
    int ret;
    char error[96];

    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !ui || !ui->app) {
        return;
    }

    if (ui->request_inflight) {
        set_settings_status(ui,
                            "Wait for the current request to finish.",
                            SMART_HOME_UI_COLOR_WARNING);
        return;
    }

    config = ui->app->model_config;
    selected = ui->settings_backend_dd
                   ? (int)lv_dropdown_get_selected(ui->settings_backend_dd)
                   : smart_home_llm_backend_index_for_config(&config);
    preset = smart_home_llm_backend_get((size_t)selected);
    if (preset) {
        strncpy(config.backend_id,
                preset->id,
                sizeof(config.backend_id) - 1u);
        config.backend_id[sizeof(config.backend_id) - 1u] = '\0';
    } else {
        strncpy(config.backend_id, "custom", sizeof(config.backend_id) - 1u);
        config.backend_id[sizeof(config.backend_id) - 1u] = '\0';
    }

    copy_textarea(config.host, sizeof(config.host), ui->settings_host_input);
    copy_textarea(config.path, sizeof(config.path), ui->settings_path_input);
    copy_textarea(config.port, sizeof(config.port), ui->settings_port_input);
    copy_textarea(config.model, sizeof(config.model), ui->settings_model_input);
    copy_textarea(config.api_key,
                  sizeof(config.api_key),
                  ui->settings_api_key_input);

    timeout_text = lv_textarea_get_text(ui->settings_timeout_input);
    timeout_ms = timeout_text ? atoi(timeout_text) : 0;
    if (timeout_ms <= 0) {
        timeout_ms = 30000;
    }
    config.timeout_ms = timeout_ms;

    max_tokens_text = lv_textarea_get_text(ui->settings_max_tokens_input);
    max_tokens = max_tokens_text ? atoi(max_tokens_text) : 0;
    if (max_tokens > 0) {
        config.max_output_tokens = (uint32_t)max_tokens;
    }

    ret = smart_home_model_config_validate(&config, error, sizeof(error));
    if (ret != AGENT_OK) {
        if (ui->app) {
            ui->app->system_status.model_status = ret;
            strncpy(ui->app->system_status.last_error,
                    error,
                    sizeof(ui->app->system_status.last_error) - 1u);
            ui->app->system_status.last_error[
                sizeof(ui->app->system_status.last_error) - 1u] = '\0';
        }
        set_settings_status(ui, error, SMART_HOME_UI_COLOR_DANGER);
        return;
    }

    ret = smart_home_agent_app_apply_model_config(ui->app, &config);
    if (ret == AGENT_OK) {
        set_settings_status(ui,
                            "Model settings applied.",
                            SMART_HOME_UI_COLOR_SUCCESS);
    } else {
        char message[96];
        snprintf(message, sizeof(message), "Apply failed: %d", ret);
        set_settings_status(ui, message, SMART_HOME_UI_COLOR_DANGER);
    }
    /* No keyboard in NSH mode — nothing to hide. */
}

static const char *tool_category_name(smart_home_tool_category_t category)
{
    switch (category) {
    case SMART_HOME_TOOL_CATEGORY_QUERY:
        return "Query";
    case SMART_HOME_TOOL_CATEGORY_CONTROL:
        return "Control";
    case SMART_HOME_TOOL_CATEGORY_SKILL:
        return "Skill";
    default:
        return "Other";
    }
}

static void create_tool_category_label(lv_obj_t *parent,
                                       smart_home_tool_category_t category)
{
    lv_obj_t *label;

    label = smart_home_lvgl_label_create(parent,
                                         tool_category_name(category),
                                         SMART_HOME_UI_COLOR_TEXT_SECONDARY,
                                         12);
    lv_obj_set_width(label, lv_pct(100));
}

static void create_tool_access_row(lv_obj_t *parent,
                                   smart_home_lvgl_t *ui,
                                   size_t index,
                                   const smart_home_tool_access_item_t *item)
{
    lv_obj_t *row;
    lv_obj_t *label;
    lv_obj_t *sw;

    row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), 34);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row,
                          LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 8, 0);

    label = smart_home_lvgl_label_create(row,
                                         item ? item->label : "",
                                         SMART_HOME_UI_COLOR_TEXT_PRIMARY,
                                         12);
    lv_obj_set_flex_grow(label, 1);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);

    sw = lv_switch_create(row);
    lv_obj_set_size(sw, 44, 24);
    lv_obj_add_event_cb(sw, tool_switch_event, LV_EVENT_VALUE_CHANGED, ui);
    if (index < SMART_HOME_TOOL_ACCESS_MAX) {
        ui->settings_tool_switches[index] = sw;
        sync_tool_switch(ui, index);
    }
}

static void create_tool_access_card(lv_obj_t *content,
                                    smart_home_lvgl_t *ui)
{
    lv_obj_t *card;
    lv_obj_t *header;
    lv_obj_t *label;
    lv_obj_t *body;
    smart_home_tool_category_t current_category =
        SMART_HOME_TOOL_CATEGORY_UNSPECIFIED;
    size_t count;
    size_t i;
    int have_category = 0;

    if (!content || !ui) {
        return;
    }

    memset(ui->settings_tool_switches,
           0,
           sizeof(ui->settings_tool_switches));

    card = lv_obj_create(content);
    lv_obj_set_size(card, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 8, 0);
    smart_home_lvgl_card_style(card);

    header = lv_obj_create(card);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, lv_pct(100), 28);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header,
                          LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(header, 6, 0);
    lv_obj_add_flag(header, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(header,
                        tool_access_toggle_event,
                        LV_EVENT_CLICKED,
                        ui);

    smart_home_lvgl_icon_create(header, ICON_TOOL, 18, 18);
    label = smart_home_lvgl_label_create(header,
                                         "Tool Access",
                                         SMART_HOME_UI_COLOR_TEXT_PRIMARY,
                                         14);
    lv_obj_set_flex_grow(label, 1);

    ui->settings_tool_access_toggle =
        smart_home_lvgl_label_create(header,
                                     "+",
                                     SMART_HOME_UI_COLOR_TEXT_SECONDARY,
                                     16);
    lv_obj_set_width(ui->settings_tool_access_toggle, 18);
    lv_obj_set_style_text_align(ui->settings_tool_access_toggle,
                                LV_TEXT_ALIGN_CENTER,
                                0);

    body = lv_obj_create(card);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 4, 0);
    lv_obj_add_flag(body, LV_OBJ_FLAG_HIDDEN);
    ui->settings_tool_access_body = body;

    count = smart_home_agent_tool_access_count();
    if (count > SMART_HOME_TOOL_ACCESS_MAX) {
        count = SMART_HOME_TOOL_ACCESS_MAX;
    }

    for (i = 0; i < count; i++) {
        const smart_home_tool_access_item_t *item =
            smart_home_agent_tool_access_get(i);

        if (!item) {
            continue;
        }

        if (!have_category || item->category != current_category) {
            current_category = item->category;
            create_tool_category_label(body, current_category);
            have_category = 1;
        }

        create_tool_access_row(body, ui, i, item);
    }
}

static lv_color_t subsystem_status_color(int status)
{
    if (status == AGENT_OK || status == SMART_HOME_WIFI_OK) {
        return SMART_HOME_UI_COLOR_SUCCESS;
    }
    if (status == SMART_HOME_STATUS_UNKNOWN) {
        return SMART_HOME_UI_COLOR_TEXT_MUTED;
    }

    return SMART_HOME_UI_COLOR_WARNING;
}

static lv_obj_t *create_status_row(lv_obj_t *parent,
                                   const char *name,
                                   const char *value,
                                   lv_color_t value_color)
{
    lv_obj_t *row;
    lv_obj_t *label;

    row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), 22);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row,
                          LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 8, 0);

    label = smart_home_lvgl_label_create(row,
                                         name,
                                         SMART_HOME_UI_COLOR_TEXT_SECONDARY,
                                         12);
    lv_obj_set_width(label, smart_home_lvgl_compact() ? 72 : 96);

    label = smart_home_lvgl_label_create(row,
                                         value,
                                         value_color,
                                         12);
    lv_obj_set_flex_grow(label, 1);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    return label;
}

static int network_status_checked(const smart_home_network_status_t *network)
{
    return network &&
           network->init_status != SMART_HOME_NETWORK_STATUS_UNKNOWN;
}

static lv_color_t network_status_color(
    const smart_home_network_status_t *network)
{
    if (!network_status_checked(network)) {
        return SMART_HOME_UI_COLOR_TEXT_MUTED;
    }

    return network->online ? SMART_HOME_UI_COLOR_SUCCESS :
                             SMART_HOME_UI_COLOR_WARNING;
}

static const char *network_status_text(
    const smart_home_network_status_t *network,
    char *buffer,
    size_t size)
{
    const char *ifname = network && network->ifname ? network->ifname : "-";

    if (!network_status_checked(network)) {
        return "Not checked";
    }

    if (network->online) {
        snprintf(buffer, size, "Online (%s)", ifname);
        return buffer;
    }

    if (network->ip_status == SMART_HOME_NETWORK_ERR_NO_IP) {
        snprintf(buffer, size, "No IP (%s)", ifname);
        return buffer;
    }

    if (network->ip_status == SMART_HOME_NETWORK_ERR_DHCP) {
        snprintf(buffer, size, "DHCP failed (%s)", ifname);
        return buffer;
    }

    if (network->dns_status == SMART_HOME_NETWORK_ERR_DNS) {
        snprintf(buffer, size, "DNS failed (%s)", ifname);
        return buffer;
    }

    snprintf(buffer, size, "Offline (%s)", ifname);
    return buffer;
}

static const char *wifi_status_text(
    const smart_home_network_status_t *network,
    char *buffer,
    size_t size)
{
    int status;

    if (!network_status_checked(network)) {
        return "Not checked";
    }

    if (network->backend != SMART_HOME_NETWORK_BACKEND_WIFI) {
        return "N/A";
    }

    status = network->init_status;
    switch (status) {
    case SMART_HOME_WIFI_OK:
        return "Associated";
    case SMART_HOME_WIFI_ERR_CONFIG:
        return "Config missing";
    case SMART_HOME_WIFI_ERR_ASSOC:
        return "Association failed";
    case SMART_HOME_WIFI_ERR_DHCP:
        return "DHCP failed";
    case SMART_HOME_WIFI_ERR_DNS:
        return "DNS failed";
    default:
        snprintf(buffer, size, "Failed (%d)", status);
        return buffer;
    }
}

static lv_color_t wifi_status_color(const smart_home_network_status_t *network)
{
    if (!network_status_checked(network) ||
        network->backend != SMART_HOME_NETWORK_BACKEND_WIFI) {
        return SMART_HOME_UI_COLOR_TEXT_MUTED;
    }

    return network->init_status == SMART_HOME_WIFI_OK ?
               SMART_HOME_UI_COLOR_SUCCESS :
               SMART_HOME_UI_COLOR_WARNING;
}

static const char *skills_status_text(const smart_home_agent_app_t *app,
                                      char *buffer,
                                      size_t size)
{
    int status = app ? app->system_status.skills_status :
                       SMART_HOME_STATUS_UNKNOWN;

    if (status == AGENT_OK) {
        snprintf(buffer,
                 size,
                 "%lu loaded",
                 (unsigned long)(app ? app->system_status.skills_loaded : 0u));
        return buffer;
    }
    if (status == SMART_HOME_STATUS_UNKNOWN) {
        return "Not checked";
    }
    if (status == AGENT_ERROR_NOTFOUND) {
        return "Not found";
    }

    snprintf(buffer, size, "Failed (%d)", status);
    return buffer;
}

static const char *simple_agent_status_text(int status,
                                            const char *ready,
                                            char *buffer,
                                            size_t size)
{
    if (status == AGENT_OK) {
        return ready;
    }
    if (status == SMART_HOME_STATUS_UNKNOWN) {
        return "Not checked";
    }

    snprintf(buffer, size, "Failed (%d)", status);
    return buffer;
}

static const char *model_status_text(const smart_home_agent_app_t *app,
                                     char *buffer,
                                     size_t size)
{
    int status = app ? app->system_status.model_status :
                       SMART_HOME_STATUS_UNKNOWN;

    if (status == AGENT_OK) {
        snprintf(buffer,
                 size,
                 "Ready (%s)",
                 app && app->model_config.backend_id[0] ?
                     app->model_config.backend_id : "custom");
        return buffer;
    }

    return simple_agent_status_text(status, "Ready", buffer, size);
}

static const char *node_gateway_status_text(const smart_home_agent_app_t *app,
                                            char *buffer,
                                            size_t size)
{
#ifndef CONFIG_SMART_HOME_NODE_GATEWAY
    (void)app;
    (void)buffer;
    (void)size;
    return "Not built";
#else
    int status = app ? app->system_status.node_gateway_status :
                       SMART_HOME_STATUS_UNKNOWN;

    if (status == AGENT_OK) {
        snprintf(buffer,
                 size,
                 "Listening (%u)",
                 (unsigned int)CONFIG_SMART_HOME_NODE_GATEWAY_PORT);
        return buffer;
    }
    if (status == SMART_HOME_STATUS_UNKNOWN) {
        return "Not checked";
    }

    snprintf(buffer, size, "Disabled (%d)", status);
    return buffer;
#endif
}

static lv_color_t node_gateway_status_color(const smart_home_agent_app_t *app)
{
#ifndef CONFIG_SMART_HOME_NODE_GATEWAY
    (void)app;
    return SMART_HOME_UI_COLOR_TEXT_MUTED;
#else
    return subsystem_status_color(app ? app->system_status.node_gateway_status :
                                        SMART_HOME_STATUS_UNKNOWN);
#endif
}

static const char *mcp_bridge_status_text(const smart_home_agent_app_t *app,
                                          char *buffer, size_t size)
{
#ifndef CONFIG_SMART_HOME_MCP_BRIDGE
    (void)app;
    (void)buffer;
    (void)size;
    return "Not built";
#else
    int status = app ? app->system_status.mcp_bridge_status :
                       SMART_HOME_STATUS_UNKNOWN;
    smart_home_mcp_state_t state;
    int last_error = 0;

    if (status == SMART_HOME_STATUS_UNKNOWN) {
        return "Not checked";
    }
    if (status != AGENT_OK) {
        snprintf(buffer, size, "Disabled (%d)", status);
        return buffer;
    }
    /* Bridge creation does not access the network. Discovery is a manual
     * operation launched from Settings. */
    if (!app->mcp_bridge
        || smart_home_mcp_bridge_get_state(app->mcp_bridge,
                                           &state,
                                           &last_error) != AGENT_OK) {
        return "Not checked";
    }
    if (state == SMART_HOME_MCP_STATE_CONNECTING) {
        return "Connecting...";
    }
    if (state == SMART_HOME_MCP_STATE_IDLE) {
        return "Manual";
    }
    if (state == SMART_HOME_MCP_STATE_READY) {
        return "Connected";
    }
    snprintf(buffer, size, "Failed (%d)", last_error);
    return buffer;
#endif
}

static lv_color_t mcp_bridge_status_color(const smart_home_agent_app_t *app)
{
#ifndef CONFIG_SMART_HOME_MCP_BRIDGE
    (void)app;
    return SMART_HOME_UI_COLOR_TEXT_MUTED;
#else
    int status = app ? app->system_status.mcp_bridge_status :
                       SMART_HOME_STATUS_UNKNOWN;
    smart_home_mcp_state_t state;

    if (status != AGENT_OK) {
        return subsystem_status_color(status);
    }
    if (app->mcp_bridge
        && smart_home_mcp_bridge_get_state(app->mcp_bridge,
                                           &state,
                                           NULL) == AGENT_OK) {
        if (state == SMART_HOME_MCP_STATE_CONNECTING) {
            return SMART_HOME_UI_COLOR_WARNING;
        }
        if (state == SMART_HOME_MCP_STATE_IDLE) {
            return SMART_HOME_UI_COLOR_TEXT_MUTED;
        }
        if (state == SMART_HOME_MCP_STATE_READY) {
            return SMART_HOME_UI_COLOR_SUCCESS;
        }
        return SMART_HOME_UI_COLOR_DANGER;
    }
    return subsystem_status_color(status);
#endif
}

#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
/* MCP discovery is manually requested, so keep this timer alive for future
 * requests and refresh both the status row and its command button. */
static lv_obj_t *s_mcp_status_label;
static lv_obj_t *s_mcp_discover_button;
static const smart_home_agent_app_t *s_mcp_app;
static lv_timer_t *s_mcp_timer;

static void mcp_status_timer_cb(lv_timer_t *timer)
{
    char buffer[32];
    smart_home_mcp_state_t state;

    (void)timer;
    if (!s_mcp_status_label || !s_mcp_app || !s_mcp_app->mcp_bridge) {
        return;
    }

    lv_label_set_text(s_mcp_status_label,
                      mcp_bridge_status_text(s_mcp_app,
                                             buffer,
                                             sizeof(buffer)));
    lv_obj_set_style_text_color(s_mcp_status_label,
                                mcp_bridge_status_color(s_mcp_app),
                                0);

    if (smart_home_mcp_bridge_get_state(s_mcp_app->mcp_bridge,
                                        &state,
                                        NULL) == AGENT_OK
        && s_mcp_discover_button) {
        if (state == SMART_HOME_MCP_STATE_CONNECTING) {
            lv_obj_add_state(s_mcp_discover_button, LV_STATE_DISABLED);
        } else {
            lv_obj_clear_state(s_mcp_discover_button, LV_STATE_DISABLED);
        }
    }
}

void smart_home_lvgl_settings_deinit(void)
{
    if (s_mcp_timer) {
        lv_timer_delete(s_mcp_timer);
        s_mcp_timer = NULL;
    }
    s_mcp_status_label = NULL;
    s_mcp_discover_button = NULL;
    s_mcp_app = NULL;
}
#else
void smart_home_lvgl_settings_deinit(void)
{
}
#endif

static const char *agent_status_text(const smart_home_agent_app_t *app,
                                     char *buffer,
                                     size_t size)
{
    const smart_home_system_status_t *status;

    if (!app) {
        return "Not checked";
    }

    status = &app->system_status;
    if (status->agent_status != AGENT_OK) {
        snprintf(buffer, size, "Init failed (%d)", status->agent_status);
        return buffer;
    }
    if (status->skills_status != AGENT_OK ||
        status->tools_status != AGENT_OK ||
        (network_status_checked(&status->network_status) &&
         !status->network_status.online)) {
        return "Degraded";
    }

    return "Ready";
}

static lv_color_t agent_status_color(const smart_home_agent_app_t *app)
{
    const smart_home_system_status_t *status;

    if (!app) {
        return SMART_HOME_UI_COLOR_TEXT_MUTED;
    }

    status = &app->system_status;
    if (status->agent_status != AGENT_OK) {
        return SMART_HOME_UI_COLOR_WARNING;
    }
    if (status->skills_status != AGENT_OK ||
        status->tools_status != AGENT_OK ||
        (network_status_checked(&status->network_status) &&
         !status->network_status.online)) {
        return SMART_HOME_UI_COLOR_WARNING;
    }

    return SMART_HOME_UI_COLOR_SUCCESS;
}

static void create_system_status_card(lv_obj_t *content,
                                      smart_home_lvgl_t *ui)
{
    const smart_home_agent_app_t *app = ui ? ui->app : NULL;
    const smart_home_system_status_t *status =
        app ? &app->system_status : NULL;
    lv_obj_t *card;
    lv_obj_t *header;
    lv_obj_t *body;
    lv_obj_t *label;
    char buffer[96];
    char value[64];
    int device_count = app ? smart_home_device_count(&app->device_state) : 0;

    card = lv_obj_create(content);
    lv_obj_set_size(card, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 6, 0);
    smart_home_lvgl_card_style(card);

    header = lv_obj_create(card);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, lv_pct(100), 28);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header,
                          LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(header, 6, 0);
    lv_obj_add_flag(header, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(header,
                        system_status_toggle_event,
                        LV_EVENT_CLICKED,
                        ui);

    smart_home_lvgl_icon_create(header, ICON_STATUS_OK, 18, 18);
    label = smart_home_lvgl_label_create(header,
                                         "System Status",
                                         SMART_HOME_UI_COLOR_TEXT_PRIMARY,
                                         14);
    lv_obj_set_flex_grow(label, 1);
    ui->settings_system_status_toggle =
        smart_home_lvgl_label_create(header,
                                     "+",
                                     SMART_HOME_UI_COLOR_TEXT_SECONDARY,
                                     16);
    lv_obj_set_width(ui->settings_system_status_toggle, 18);
    lv_obj_set_style_text_align(ui->settings_system_status_toggle,
                                LV_TEXT_ALIGN_CENTER,
                                0);

    body = lv_obj_create(card);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 6, 0);
    lv_obj_add_flag(body, LV_OBJ_FLAG_HIDDEN);
    ui->settings_system_status_body = body;

    create_status_row(body,
                      "Network",
                      network_status_text(status ? &status->network_status :
                                                   NULL,
                                          buffer,
                                          sizeof(buffer)),
                      network_status_color(status ? &status->network_status :
                                                    NULL));

    create_status_row(body,
                      "Platform",
                      status ?
                          smart_home_network_platform_name(
                              status->network_status.platform) :
                          "Unknown",
                      SMART_HOME_UI_COLOR_TEXT_SECONDARY);

    create_status_row(body,
                      "Wi-Fi",
                      wifi_status_text(status ? &status->network_status : NULL,
                                       buffer,
                                       sizeof(buffer)),
                      wifi_status_color(status ? &status->network_status :
                                                 NULL));

    create_status_row(body,
                      "Skills",
                      skills_status_text(app, buffer, sizeof(buffer)),
                      subsystem_status_color(status ? status->skills_status :
                                                 SMART_HOME_STATUS_UNKNOWN));

    create_status_row(body,
                      "Tools",
                      simple_agent_status_text(status ? status->tools_status :
                                                   SMART_HOME_STATUS_UNKNOWN,
                                               "Ready",
                                               buffer,
                                               sizeof(buffer)),
                      subsystem_status_color(status ? status->tools_status :
                                                 SMART_HOME_STATUS_UNKNOWN));

    create_status_row(body,
                      "Model API",
                      model_status_text(app, buffer, sizeof(buffer)),
                      subsystem_status_color(status ? status->model_status :
                                                 SMART_HOME_STATUS_UNKNOWN));

    create_status_row(body,
                      "Agent",
                      agent_status_text(app, buffer, sizeof(buffer)),
                      agent_status_color(app));

    create_status_row(body,
                      "Node Gateway",
                      node_gateway_status_text(app, buffer, sizeof(buffer)),
                      node_gateway_status_color(app));

#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
    s_mcp_status_label =
        create_status_row(body,
                          "MCP Bridge",
                          mcp_bridge_status_text(app, buffer, sizeof(buffer)),
                          mcp_bridge_status_color(app));
    s_mcp_app = app;
    if (s_mcp_timer) {
        lv_timer_delete(s_mcp_timer);
        s_mcp_timer = NULL;
    }
    if (s_mcp_status_label && s_mcp_app && s_mcp_app->mcp_bridge) {
        s_mcp_timer = lv_timer_create(mcp_status_timer_cb, 1000, NULL);
    }
    s_mcp_discover_button = lv_btn_create(body);
    lv_obj_remove_style_all(s_mcp_discover_button);
    lv_obj_set_size(s_mcp_discover_button, 112, 32);
    lv_obj_set_style_radius(s_mcp_discover_button, 6, 0);
    smart_home_lvgl_set_bg(s_mcp_discover_button, SMART_HOME_UI_COLOR_PRIMARY);
    lv_obj_add_event_cb(s_mcp_discover_button,
                        mcp_discover_event,
                        LV_EVENT_CLICKED,
                        ui);
    label = smart_home_lvgl_label_create(s_mcp_discover_button,
                                         "Discover MCP",
                                         lv_color_white(),
                                         12);
    lv_obj_center(label);
    ui->settings_mcp_discover_btn = s_mcp_discover_button;
#else
    create_status_row(body,
                      "MCP Bridge",
                      mcp_bridge_status_text(app, buffer, sizeof(buffer)),
                      mcp_bridge_status_color(app));
#endif

    snprintf(value, sizeof(value), "%d devices", device_count);
    create_status_row(body,
                      "Devices",
                      value,
                      SMART_HOME_UI_COLOR_TEXT_SECONDARY);

    if (status && status->last_error[0]) {
        create_status_row(body,
                          "Last",
                          status->last_error,
                          SMART_HOME_UI_COLOR_WARNING);
    }
}

void smart_home_lvgl_build_settings_screen(smart_home_lvgl_t *ui)
{
    lv_obj_t *screen;
    lv_obj_t *content;
    lv_obj_t *title;
    lv_obj_t *card;
    lv_obj_t *model_body;
    lv_obj_t *button;
    lv_obj_t *label;
    char timeout_text[16];
    char max_tokens_text[16];
    const smart_home_model_config_t *config;
    int selected_backend;
    int content_w = smart_home_lvgl_content_w();
    int content_h = smart_home_lvgl_disp_h() - SMART_HOME_NAV_H -
                    SMART_HOME_NAV_BOTTOM_PAD -
                    (smart_home_lvgl_compact() ? 44 : 50);
    int pad_x = smart_home_lvgl_pad_x();

    screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(screen);
    smart_home_lvgl_set_bg(screen, SMART_HOME_UI_COLOR_BG);
    ui->screen_settings = screen;

    title = smart_home_lvgl_label_create(screen,
                                         "Settings",
                                         SMART_HOME_UI_COLOR_TEXT_PRIMARY,
                                         16);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, pad_x, 12);

    content = lv_obj_create(screen);
    lv_obj_remove_style_all(content);
    lv_obj_set_size(content, content_w, content_h);
    lv_obj_align(content,
                 LV_ALIGN_TOP_MID,
                 0,
                 smart_home_lvgl_compact() ? 40 : 44);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content, 8, 0);
    lv_obj_set_scroll_dir(content, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_AUTO);
    smart_home_lvgl_set_bg(content, SMART_HOME_UI_COLOR_BG);
    ui->settings_page = content;

    card = lv_obj_create(content);
    lv_obj_set_size(card, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 8, 0);
    smart_home_lvgl_card_style(card);

    /* "Model API" header: icon + label + collapse toggle */
    {
        lv_obj_t *header = lv_obj_create(card);
        lv_obj_remove_style_all(header);
        lv_obj_set_size(header, lv_pct(100), 28);
        lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(header, 0, 0);
        lv_obj_set_style_pad_all(header, 0, 0);
        lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(header,
                              LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(header, 6, 0);
        lv_obj_add_flag(header, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(header,
                            model_api_toggle_event,
                            LV_EVENT_CLICKED,
                            ui);

        smart_home_lvgl_icon_create(header, ICON_SETTING_AI, 18, 18);
        label = smart_home_lvgl_label_create(header,
                                             "Model API",
                                             SMART_HOME_UI_COLOR_TEXT_PRIMARY,
                                             14);
        lv_obj_set_flex_grow(label, 1);

        ui->settings_model_api_toggle =
            smart_home_lvgl_label_create(header,
                                         "+",
                                         SMART_HOME_UI_COLOR_TEXT_SECONDARY,
                                         16);
        lv_obj_set_width(ui->settings_model_api_toggle, 18);
        lv_obj_set_style_text_align(ui->settings_model_api_toggle,
                                    LV_TEXT_ALIGN_CENTER,
                                    0);
    }

    model_body = lv_obj_create(card);
    lv_obj_remove_style_all(model_body);
    lv_obj_set_size(model_body, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(model_body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(model_body, 8, 0);
    lv_obj_add_flag(model_body, LV_OBJ_FLAG_HIDDEN);
    ui->settings_model_api_body = model_body;

    config = ui->app ? &ui->app->model_config : NULL;
    snprintf(timeout_text,
             sizeof(timeout_text),
             "%d",
             config ? config->timeout_ms : 30000);
    snprintf(max_tokens_text,
             sizeof(max_tokens_text),
             "%lu",
             (unsigned long)(config ? config->max_output_tokens : 512u));
    selected_backend = smart_home_llm_backend_index_for_config(config);
    if (selected_backend < 0) {
        selected_backend = 0;
    }

    {
        lv_obj_t *wrap;
        lv_obj_t *field_label;

        wrap = lv_obj_create(model_body);
        lv_obj_remove_style_all(wrap);
        lv_obj_set_size(wrap,
                        lv_pct(100),
                        smart_home_lvgl_compact() ? 54 : 58);
        lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(wrap, 4, 0);

        field_label = smart_home_lvgl_label_create(
            wrap,
            "Backend",
            SMART_HOME_UI_COLOR_TEXT_SECONDARY,
            12);
        lv_obj_set_width(field_label, lv_pct(100));

        ui->settings_backend_dd = lv_dropdown_create(wrap);
        lv_dropdown_set_options(ui->settings_backend_dd,
                                "DeepSeek\nKimi\nQwen\nOpenAI\nCustom");
        lv_dropdown_set_selected(ui->settings_backend_dd,
                                 (uint16_t)selected_backend);
        lv_obj_set_size(ui->settings_backend_dd, lv_pct(100), 32);
        lv_obj_set_style_text_font(ui->settings_backend_dd,
                                   smart_home_lvgl_font(12),
                                   0);
        lv_obj_add_event_cb(ui->settings_backend_dd,
                            backend_dropdown_event,
                            LV_EVENT_VALUE_CHANGED,
                            ui);
    }

    ui->settings_host_input =
        create_settings_input(model_body,
                              ui,
                              "Host",
                              config ? config->host : "",
                              sizeof(((smart_home_model_config_t *)0)->host) - 1u,
                              0);
    ui->settings_path_input =
        create_settings_input(model_body,
                              ui,
                              "Path",
                              config ? config->path : "",
                              sizeof(((smart_home_model_config_t *)0)->path) - 1u,
                              0);
    ui->settings_port_input =
        create_settings_input(model_body,
                              ui,
                              "Port",
                              config ? config->port : "443",
                              sizeof(((smart_home_model_config_t *)0)->port) - 1u,
                              0);
    ui->settings_model_input =
        create_settings_input(model_body,
                              ui,
                              "Model",
                              config ? config->model : "",
                              sizeof(((smart_home_model_config_t *)0)->model) - 1u,
                              0);
    ui->settings_api_key_input =
        create_settings_input(model_body,
                              ui,
                              "API Key",
                              config ? config->api_key : "",
                              sizeof(((smart_home_model_config_t *)0)->api_key) - 1u,
                              1);
    ui->settings_timeout_input =
        create_settings_input(model_body,
                              ui,
                              "Timeout ms",
                              timeout_text,
                              8,
                              0);
    ui->settings_max_tokens_input =
        create_settings_input(model_body,
                              ui,
                              "Max output tokens",
                              max_tokens_text,
                              8,
                              0);

    button = lv_btn_create(model_body);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, 96, 34);
    lv_obj_set_style_radius(button, 8, 0);
    smart_home_lvgl_set_bg(button, SMART_HOME_UI_COLOR_PRIMARY);
    lv_obj_add_event_cb(button, apply_settings_event, LV_EVENT_CLICKED, ui);
    label = smart_home_lvgl_label_create(button, "Apply", lv_color_white(), 12);
    lv_obj_center(label);

    ui->settings_status_label =
        smart_home_lvgl_label_create(model_body,
                                     "Edits apply to this running session.",
                                     SMART_HOME_UI_COLOR_TEXT_MUTED,
                                     12);
    lv_label_set_long_mode(ui->settings_status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(ui->settings_status_label, lv_pct(100));

    create_tool_access_card(content, ui);

    create_system_status_card(content, ui);

    ui->settings_keyboard = lv_keyboard_create(screen);
    lv_obj_set_style_pad_all(ui->settings_keyboard, 2, 0);
    lv_obj_add_event_cb(ui->settings_keyboard,
                        settings_keyboard_event,
                        LV_EVENT_ALL,
                        ui);
    layout_settings_keyboard(ui, 0);

    card = lv_obj_create(content);
    lv_obj_set_size(card, lv_pct(100), LV_SIZE_CONTENT);
    smart_home_lvgl_card_style(card);
    label = smart_home_lvgl_label_create(
        card,
        "Device Panel\nPanel controls local device state. Chat shows Agent tool traces.",
        SMART_HOME_UI_COLOR_TEXT_SECONDARY,
        12);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, content_w - 44);

    smart_home_lvgl_build_nav_bar(screen, ui);
}
