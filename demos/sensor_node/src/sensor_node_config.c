/* SPDX-License-Identifier: Apache-2.0 */

#include "sensor_node_config.h"

#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "cagent_addons/cjson_compat.h"
#include "cagent_addons/errors.h"
#include "cagent_addons/node_proto.h"

static void secure_clear(void *buffer, size_t size)
{
    volatile unsigned char *cursor = buffer;
    while (size-- > 0) *cursor++ = 0;
}

static int copy_text(char *output, size_t output_size, const char *input,
                     bool required)
{
    size_t length;
    if (!output || output_size == 0 || !input) return CADDONS_ERR_INVALID;
    length = strlen(input);
    if ((required && length == 0) || length >= output_size)
        return CADDONS_ERR_LIMIT;
    memcpy(output, input, length + 1);
    return CADDONS_OK;
}

static bool only_whitespace(const char *cursor, const char *end)
{
    while (cursor < end && isspace((unsigned char)*cursor)) cursor++;
    return cursor == end;
}

static cJSON *parse_exact_json(const char *json, size_t json_length)
{
    const char *end = NULL;
    cJSON *root;
    if (!json || json_length == 0) return NULL;
    root = cJSON_ParseWithLengthOpts(json, json_length, &end, 0);
    if (!root || !end || !only_whitespace(end, json + json_length)) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

static int read_config_file(const char *path, char *buffer,
                            size_t buffer_size, size_t *length_out)
{
    FILE *stream;
    size_t length;
    if (!path || !buffer || buffer_size < 2 || !length_out)
        return CADDONS_ERR_INVALID;
    stream = fopen(path, "rb");
    if (!stream) return CADDONS_ERR_NOT_FOUND;
    length = fread(buffer, 1, buffer_size, stream);
    if (ferror(stream)) {
        fclose(stream);
        return CADDONS_ERR_INTERNAL;
    }
    if (!feof(stream)) {
        fclose(stream);
        return CADDONS_ERR_LIMIT;
    }
    fclose(stream);
    if (length == 0 || length >= buffer_size) return CADDONS_ERR_LIMIT;
    buffer[length] = '\0';
    *length_out = length;
    return CADDONS_OK;
}

static const char *required_string(cJSON *object, const char *name)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    const char *value = cJSON_GetStringValue(item);
    return value && value[0] ? value : NULL;
}

static int parse_profile(cJSON *root, sensor_node_profile_t *profile)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, "profile");
    const char *value;
    if (!item) {
        *profile = SENSOR_NODE_PROFILE_COMBINED;
        return CADDONS_OK;
    }
    value = cJSON_GetStringValue(item);
    if (!value) return CADDONS_ERR_INVALID;
    if (strcmp(value, "combined") == 0)
        *profile = SENSOR_NODE_PROFILE_COMBINED;
    else if (strcmp(value, "temperature") == 0)
        *profile = SENSOR_NODE_PROFILE_TEMPERATURE;
    else if (strcmp(value, "fan") == 0)
        *profile = SENSOR_NODE_PROFILE_FAN;
    else
        return CADDONS_ERR_INVALID;
    return CADDONS_OK;
}

static int parse_fault_target(const char *value,
                              sensor_node_fault_target_t *target)
{
    if (!value || !value[0])
        *target = SENSOR_NODE_FAULT_ALL;
    else if (strcmp(value, "get_temperature") == 0)
        *target = SENSOR_NODE_FAULT_GET_TEMPERATURE;
    else if (strcmp(value, "set_fan") == 0)
        *target = SENSOR_NODE_FAULT_SET_FAN;
    else
        return CADDONS_ERR_INVALID;
    return CADDONS_OK;
}

static int parse_fault(cJSON *root, sensor_node_fault_config_t *fault)
{
    cJSON *object = cJSON_GetObjectItemCaseSensitive(root, "fault");
    cJSON *item;
    const char *value;
    memset(fault, 0, sizeof(*fault));
    fault->target = SENSOR_NODE_FAULT_ALL;
    if (!object) return CADDONS_OK;
    if (!cJSON_IsObject(object)) return CADDONS_ERR_INVALID;
    item = cJSON_GetObjectItemCaseSensitive(object, "command");
    if (item) {
        value = cJSON_GetStringValue(item);
        if (!value || parse_fault_target(value, &fault->target) != CADDONS_OK)
            return CADDONS_ERR_INVALID;
    }
    item = cJSON_GetObjectItemCaseSensitive(object, "mode");
    if (item && !cJSON_IsString(item)) return CADDONS_ERR_INVALID;
    value = item ? cJSON_GetStringValue(item) : "none";
    if (strcmp(value, "none") == 0)
        fault->mode = SENSOR_NODE_FAULT_NONE;
    else if (strcmp(value, "delay") == 0)
        fault->mode = SENSOR_NODE_FAULT_DELAY;
    else if (strcmp(value, "error") == 0)
        fault->mode = SENSOR_NODE_FAULT_ERROR;
    else
        return CADDONS_ERR_INVALID;
    item = cJSON_GetObjectItemCaseSensitive(object, "delay_ms");
    if (item) {
        if (!cJSON_IsNumber(item) || item->valuedouble < 0
            || item->valuedouble > SENSOR_NODE_MAX_FAULT_DELAY_MS
            || floor(item->valuedouble) != item->valuedouble)
            return CADDONS_ERR_INVALID;
        fault->delay_ms = (uint32_t)item->valuedouble;
    }
    if (fault->mode == SENSOR_NODE_FAULT_DELAY && fault->delay_ms == 0)
        return CADDONS_ERR_INVALID;
    return CADDONS_OK;
}

static bool profile_supports_fault(sensor_node_profile_t profile,
                                   sensor_node_fault_target_t target)
{
    if (target == SENSOR_NODE_FAULT_ALL) return true;
    if (target == SENSOR_NODE_FAULT_GET_TEMPERATURE)
        return profile != SENSOR_NODE_PROFILE_FAN;
    if (target == SENSOR_NODE_FAULT_SET_FAN)
        return profile != SENSOR_NODE_PROFILE_TEMPERATURE;
    return false;
}

int sensor_node_config_parse(const char *json, size_t json_length,
                             sensor_node_config_t *config)
{
    char sanitized[CAGENT_ADDONS_NODE_ID_SIZE + 1];
    const char *value;
    cJSON *root;
    cJSON *item;
    int rc = CADDONS_ERR_INVALID;
    if (!json || !config) return CADDONS_ERR_INVALID;
    memset(config, 0, sizeof(*config));
    config->profile = SENSOR_NODE_PROFILE_COMBINED;
    config->temperature_c = 26.5;
    config->fault.target = SENSOR_NODE_FAULT_ALL;
    root = parse_exact_json(json, json_length);
    if (!root || !cJSON_IsObject(root)) {
        rc = CADDONS_ERR_PARSE;
        goto out;
    }
    item = cJSON_GetObjectItemCaseSensitive(root, "version");
    if (!cJSON_IsNumber(item) || item->valuedouble != SENSOR_NODE_CONFIG_VERSION) {
        rc = CADDONS_ERR_VERSION;
        goto out;
    }
    value = required_string(root, "endpoint");
    if (!value || strncmp(value, "ws://", 5) != 0
        || copy_text(config->endpoint, sizeof(config->endpoint), value, true)
           != CADDONS_OK)
        goto out;
    value = required_string(root, "auth_token");
    if (!value || copy_text(config->auth_token, sizeof(config->auth_token),
                            value, true) != CADDONS_OK)
        goto out;
    value = required_string(root, "node_id");
    if (!value || copy_text(config->node_id, sizeof(config->node_id), value, true)
                  != CADDONS_OK
        || caddons_node_sanitize_name(value, sanitized, sizeof(sanitized))
           != CADDONS_OK
        || strcmp(value, sanitized) != 0)
        goto out;
    item = cJSON_GetObjectItemCaseSensitive(root, "display_name");
    value = item ? cJSON_GetStringValue(item) : config->node_id;
    if (!value || !value[0]
        || copy_text(config->display_name, sizeof(config->display_name),
                     value, true) != CADDONS_OK)
        goto out;
    rc = parse_profile(root, &config->profile);
    if (rc != CADDONS_OK) goto out;
    item = cJSON_GetObjectItemCaseSensitive(root, "temperature_c");
    if (item) {
        if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble)
            || item->valuedouble < -40.0 || item->valuedouble > 125.0) {
            rc = CADDONS_ERR_INVALID;
            goto out;
        }
        config->temperature_c = item->valuedouble;
    }
    rc = parse_fault(root, &config->fault);
    if (rc != CADDONS_OK) goto out;
    if (!profile_supports_fault(config->profile, config->fault.target)) {
        rc = CADDONS_ERR_INVALID;
        goto out;
    }
    rc = CADDONS_OK;
out:
    cJSON_Delete(root);
    if (rc != CADDONS_OK) sensor_node_config_clear(config);
    return rc;
}

int sensor_node_config_load(const char *path, sensor_node_config_t *config)
{
    char buffer[SENSOR_NODE_CONFIG_MAX_SIZE + 1];
    size_t length = 0;
    int rc;
    if (!config) return CADDONS_ERR_INVALID;
    memset(config, 0, sizeof(*config));
    rc = read_config_file(path, buffer, sizeof(buffer), &length);
    if (rc == CADDONS_OK)
        rc = sensor_node_config_parse(buffer, length, config);
    secure_clear(buffer, sizeof(buffer));
    return rc;
}

void sensor_node_config_clear_secret(sensor_node_config_t *config)
{
    if (config)
        secure_clear(config->auth_token, sizeof(config->auth_token));
}

void sensor_node_config_clear(sensor_node_config_t *config)
{
    if (config) secure_clear(config, sizeof(*config));
}
