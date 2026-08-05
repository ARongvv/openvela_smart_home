/* SPDX-License-Identifier: Apache-2.0 */

#include "sensor_node_tools.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "cagent_addons/cjson_compat.h"
#include "cagent_addons/errors.h"

static const caddons_node_command_entry_t g_temperature_command = {
    .metadata = {
        .command = "get_temperature",
        .description =
            "Read the current sensor temperature in degrees Celsius.",
        .input_schema_json =
            "{\"type\":\"object\",\"properties\":{},"
            "\"additionalProperties\":false}",
        .risk = CADDONS_TOOL_RISK_READ_ONLY,
        .timeout_ms = 2000,
    },
};

static const caddons_node_command_entry_t g_fan_command = {
    .metadata = {
        .command = "set_fan",
        .description = "Turn the fan on or off and optionally set its speed.",
        .input_schema_json =
            "{\"type\":\"object\",\"properties\":{"
            "\"on\":{\"type\":\"boolean\"},"
            "\"speed\":{\"type\":\"string\",\"enum\":["
            "\"low\",\"medium\",\"high\",\"auto\"]}},"
            "\"required\":[\"on\"],\"additionalProperties\":false}",
        .risk = CADDONS_TOOL_RISK_SIDE_EFFECT,
        .timeout_ms = 3000,
    },
};

static bool only_whitespace(const char *cursor, const char *end)
{
    while (cursor < end && isspace((unsigned char)*cursor)) cursor++;
    return cursor == end;
}

static cJSON *parse_arguments(const char *json)
{
    const char *end = NULL;
    size_t length;
    cJSON *root;
    if (!json) return NULL;
    length = strlen(json);
    root = cJSON_ParseWithLengthOpts(json, length, &end, 0);
    if (!root || !end || !only_whitespace(end, json + length)) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

static int get_temperature_command(const char *arguments_json,
                                   char *result_json, size_t result_size,
                                   void *user_data)
{
    sensor_node_device_t *device = user_data;
    cJSON *arguments = parse_arguments(arguments_json);
    double temperature_c;
    int length;
    int rc;
    if (!arguments || !cJSON_IsObject(arguments) || arguments->child) {
        cJSON_Delete(arguments);
        return CADDONS_ERR_INVALID;
    }
    cJSON_Delete(arguments);
    rc = sensor_node_device_get_temperature(device, &temperature_c);
    if (rc != CADDONS_OK) return rc;
    length = snprintf(result_json, result_size,
                      "{\"temperature_c\":%.1f,\"unit\":\"C\"}",
                      temperature_c);
    return length < 0 || (size_t)length >= result_size
        ? CADDONS_ERR_LIMIT : CADDONS_OK;
}

static int parse_fan_arguments(cJSON *arguments, bool *on,
                               bool *has_speed,
                               sensor_node_fan_speed_t *speed)
{
    cJSON *child;
    cJSON *item;
    bool saw_on = false;
    bool saw_speed = false;
    for (child = arguments->child; child; child = child->next) {
        if (!child->string) return CADDONS_ERR_INVALID;
        if (strcmp(child->string, "on") == 0) {
            if (saw_on) return CADDONS_ERR_INVALID;
            saw_on = true;
        } else if (strcmp(child->string, "speed") == 0) {
            if (saw_speed) return CADDONS_ERR_INVALID;
            saw_speed = true;
        } else {
            return CADDONS_ERR_INVALID;
        }
    }
    item = cJSON_GetObjectItemCaseSensitive(arguments, "on");
    if (!cJSON_IsBool(item)) return CADDONS_ERR_INVALID;
    *on = cJSON_IsTrue(item);
    item = cJSON_GetObjectItemCaseSensitive(arguments, "speed");
    *has_speed = item != NULL;
    if (item && (!cJSON_IsString(item)
                 || sensor_node_fan_speed_parse(cJSON_GetStringValue(item),
                                                speed) != CADDONS_OK))
        return CADDONS_ERR_INVALID;
    return CADDONS_OK;
}

static int set_fan_command(const char *arguments_json,
                           char *result_json, size_t result_size,
                           void *user_data)
{
    sensor_node_device_t *device = user_data;
    sensor_node_fan_speed_t speed = SENSOR_NODE_FAN_AUTO;
    cJSON *arguments = parse_arguments(arguments_json);
    bool has_speed;
    bool on;
    int length;
    int rc;
    if (!arguments || !cJSON_IsObject(arguments)) {
        cJSON_Delete(arguments);
        return CADDONS_ERR_INVALID;
    }
    rc = parse_fan_arguments(arguments, &on, &has_speed, &speed);
    cJSON_Delete(arguments);
    if (rc != CADDONS_OK) return rc;
    rc = sensor_node_device_set_fan(device, on,
                                    has_speed ? &speed : NULL);
    if (rc != CADDONS_OK) return rc;
    length = snprintf(
        result_json, result_size, "{\"on\":%s,\"speed\":\"%s\"}",
        sensor_node_device_fan_is_on(device) ? "true" : "false",
        sensor_node_fan_speed_name(sensor_node_device_fan_speed(device)));
    return length < 0 || (size_t)length >= result_size
        ? CADDONS_ERR_LIMIT : CADDONS_OK;
}

static void add_command(sensor_node_tools_t *tools,
                        const caddons_node_command_entry_t *template,
                        caddons_node_command_fn execute,
                        sensor_node_device_t *device)
{
    caddons_node_command_entry_t *entry = &tools->entries[tools->count++];
    *entry = *template;
    entry->execute = execute;
    entry->user_data = device;
}

int sensor_node_tools_init(sensor_node_tools_t *tools,
                           sensor_node_profile_t profile,
                           sensor_node_device_t *device)
{
    if (!tools || !device || profile < SENSOR_NODE_PROFILE_TEMPERATURE
        || profile > SENSOR_NODE_PROFILE_COMBINED)
        return CADDONS_ERR_INVALID;
    memset(tools, 0, sizeof(*tools));
    if (profile != SENSOR_NODE_PROFILE_FAN)
        add_command(tools, &g_temperature_command,
                    get_temperature_command, device);
    if (profile != SENSOR_NODE_PROFILE_TEMPERATURE)
        add_command(tools, &g_fan_command, set_fan_command, device);
    return CADDONS_OK;
}

const caddons_node_command_entry_t *sensor_node_tools_entries(
    const sensor_node_tools_t *tools)
{
    return tools ? tools->entries : NULL;
}

size_t sensor_node_tools_count(const sensor_node_tools_t *tools)
{
    return tools ? tools->count : 0;
}

const caddons_node_command_entry_t *sensor_node_tools_find(
    const sensor_node_tools_t *tools, const char *command)
{
    size_t index;
    if (!tools || !command) return NULL;
    for (index = 0; index < tools->count; index++) {
        if (strcmp(tools->entries[index].metadata.command, command) == 0)
            return &tools->entries[index];
    }
    return NULL;
}
