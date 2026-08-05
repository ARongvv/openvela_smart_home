/* SPDX-License-Identifier: Apache-2.0 */

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "cagent_addons/errors.h"
#include "cagent_addons/cjson_compat.h"
#include "cagent_addons/node_client.h"
#include "cagent_addons/node_proto.h"
#include "cagent_addons/ws_transport.h"

#ifndef CONFIG_SENSOR_NODE_CONFIG_PATH
#define CONFIG_SENSOR_NODE_CONFIG_PATH "/data/sensor_node.json"
#endif

#define SENSOR_NODE_CONFIG_VERSION 1
#define SENSOR_NODE_CONFIG_MAX_SIZE 2048
#define SENSOR_NODE_ENDPOINT_SIZE 256
#define SENSOR_NODE_SPEED_SIZE 16
#define SENSOR_NODE_MAX_FAULT_DELAY_MS 60000u

typedef enum {
    SENSOR_PROFILE_TEMPERATURE = 0,
    SENSOR_PROFILE_FAN,
    SENSOR_PROFILE_COMBINED,
} sensor_profile_t;

typedef enum {
    SENSOR_FAULT_NONE = 0,
    SENSOR_FAULT_DELAY,
    SENSOR_FAULT_ERROR,
} sensor_fault_mode_t;

typedef struct {
    char endpoint[SENSOR_NODE_ENDPOINT_SIZE];
    char auth_token[sizeof(((caddons_node_connect_t *)0)->auth_token)];
    char node_id[CAGENT_ADDONS_NODE_ID_SIZE + 1];
    char display_name[CAGENT_ADDONS_MAX_DESCRIPTION_SIZE + 1];
    sensor_profile_t profile;
    double temperature_c;
    char fault_command[CAGENT_ADDONS_COMMAND_NAME_SIZE + 1];
    sensor_fault_mode_t fault_mode;
    uint32_t fault_delay_ms;
} sensor_node_config_t;

typedef struct {
    double temperature_c;
    bool fan_on;
    char fan_speed[SENSOR_NODE_SPEED_SIZE];
    char fault_command[CAGENT_ADDONS_COMMAND_NAME_SIZE + 1];
    sensor_fault_mode_t fault_mode;
    uint32_t fault_delay_ms;
} sensor_node_state_t;

static volatile sig_atomic_t g_stop_requested;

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

static bool json_has_only_whitespace(const char *cursor, const char *end)
{
    while (cursor < end && isspace((unsigned char)*cursor)) cursor++;
    return cursor == end;
}

static cJSON *parse_exact_json(const char *text)
{
    const char *end = NULL;
    size_t length;
    cJSON *root;
    if (!text) return NULL;
    length = strlen(text);
    root = cJSON_ParseWithLengthOpts(text, length, &end, 0);
    if (!root || !json_has_only_whitespace(end, text + length)) {
        cJSON_Delete(root);
        return NULL;
    }
    return root;
}

static int read_config_file(const char *path, char *buffer, size_t buffer_size,
                            size_t *length_out)
{
    FILE *stream;
    size_t length;
    if (!path || !buffer || buffer_size < 2) return CADDONS_ERR_INVALID;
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
    if (length_out) *length_out = length;
    return CADDONS_OK;
}

static const char *required_string(cJSON *object, const char *name)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    const char *value = cJSON_GetStringValue(item);
    return value && value[0] ? value : NULL;
}

static int parse_profile(const char *value, sensor_profile_t *profile)
{
    if (!value || strcmp(value, "combined") == 0)
        *profile = SENSOR_PROFILE_COMBINED;
    else if (strcmp(value, "temperature") == 0)
        *profile = SENSOR_PROFILE_TEMPERATURE;
    else if (strcmp(value, "fan") == 0)
        *profile = SENSOR_PROFILE_FAN;
    else
        return CADDONS_ERR_INVALID;
    return CADDONS_OK;
}

static int parse_fault(cJSON *root, sensor_node_config_t *config)
{
    cJSON *fault = cJSON_GetObjectItemCaseSensitive(root, "fault");
    cJSON *item;
    const char *value;
    config->fault_mode = SENSOR_FAULT_NONE;
    if (!fault) return CADDONS_OK;
    if (!cJSON_IsObject(fault)) return CADDONS_ERR_INVALID;
    item = cJSON_GetObjectItemCaseSensitive(fault, "command");
    if (item) {
        value = cJSON_GetStringValue(item);
        if (!value || copy_text(config->fault_command,
                                sizeof(config->fault_command), value, false)
                      != CADDONS_OK)
            return CADDONS_ERR_INVALID;
    }
    item = cJSON_GetObjectItemCaseSensitive(fault, "mode");
    if (item && !cJSON_IsString(item)) return CADDONS_ERR_INVALID;
    value = item ? cJSON_GetStringValue(item) : "none";
    if (strcmp(value, "none") == 0)
        config->fault_mode = SENSOR_FAULT_NONE;
    else if (strcmp(value, "delay") == 0)
        config->fault_mode = SENSOR_FAULT_DELAY;
    else if (strcmp(value, "error") == 0)
        config->fault_mode = SENSOR_FAULT_ERROR;
    else
        return CADDONS_ERR_INVALID;
    item = cJSON_GetObjectItemCaseSensitive(fault, "delay_ms");
    if (item) {
        if (!cJSON_IsNumber(item) || item->valuedouble < 0
            || item->valuedouble > SENSOR_NODE_MAX_FAULT_DELAY_MS
            || floor(item->valuedouble) != item->valuedouble)
            return CADDONS_ERR_INVALID;
        config->fault_delay_ms = (uint32_t)item->valuedouble;
    }
    if (config->fault_mode == SENSOR_FAULT_DELAY
        && config->fault_delay_ms == 0)
        return CADDONS_ERR_INVALID;
    return CADDONS_OK;
}

static bool profile_has_command(sensor_profile_t profile, const char *command)
{
    if (!command || !command[0]) return true;
    if (strcmp(command, "get_temperature") == 0)
        return profile != SENSOR_PROFILE_FAN;
    if (strcmp(command, "set_fan") == 0)
        return profile != SENSOR_PROFILE_TEMPERATURE;
    return false;
}

static int load_config(const char *path, sensor_node_config_t *config)
{
    char buffer[SENSOR_NODE_CONFIG_MAX_SIZE + 1];
    char sanitized[CAGENT_ADDONS_NODE_ID_SIZE + 1];
    const char *value;
    cJSON *root = NULL;
    cJSON *item;
    int rc;
    memset(config, 0, sizeof(*config));
    config->profile = SENSOR_PROFILE_COMBINED;
    config->temperature_c = 26.5;
    rc = read_config_file(path, buffer, sizeof(buffer), NULL);
    if (rc != CADDONS_OK) return rc;
    root = parse_exact_json(buffer);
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
           != CADDONS_OK) {
        rc = CADDONS_ERR_INVALID;
        goto out;
    }
    value = required_string(root, "auth_token");
    if (!value || copy_text(config->auth_token, sizeof(config->auth_token),
                            value, true) != CADDONS_OK) {
        rc = CADDONS_ERR_INVALID;
        goto out;
    }
    value = required_string(root, "node_id");
    if (!value || copy_text(config->node_id, sizeof(config->node_id), value, true)
                  != CADDONS_OK
        || caddons_node_sanitize_name(value, sanitized, sizeof(sanitized))
           != CADDONS_OK
        || strcmp(value, sanitized) != 0) {
        rc = CADDONS_ERR_INVALID;
        goto out;
    }
    value = required_string(root, "display_name");
    item = cJSON_GetObjectItemCaseSensitive(root, "display_name");
    if (item && !value) {
        rc = CADDONS_ERR_INVALID;
        goto out;
    }
    if (!value) value = config->node_id;
    if (copy_text(config->display_name, sizeof(config->display_name), value, true)
        != CADDONS_OK) {
        rc = CADDONS_ERR_LIMIT;
        goto out;
    }
    item = cJSON_GetObjectItemCaseSensitive(root, "profile");
    if (item && !cJSON_IsString(item)) {
        rc = CADDONS_ERR_INVALID;
        goto out;
    }
    value = item ? cJSON_GetStringValue(item) : NULL;
    rc = parse_profile(value, &config->profile);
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
    rc = parse_fault(root, config);
    if (rc != CADDONS_OK) goto out;
    if (!profile_has_command(config->profile, config->fault_command)) {
        rc = CADDONS_ERR_INVALID;
        goto out;
    }
    rc = CADDONS_OK;
out:
    cJSON_Delete(root);
    secure_clear(buffer, sizeof(buffer));
    if (rc != CADDONS_OK) secure_clear(config, sizeof(*config));
    return rc;
}

static void sleep_ms(uint32_t milliseconds)
{
    struct timespec request;
    struct timespec remaining;
    request.tv_sec = milliseconds / 1000u;
    request.tv_nsec = (long)(milliseconds % 1000u) * 1000000L;
    while (nanosleep(&request, &remaining) != 0 && errno == EINTR)
        request = remaining;
}

static int apply_fault(sensor_node_state_t *state, const char *command)
{
    if (state->fault_mode == SENSOR_FAULT_NONE
        || (state->fault_command[0]
            && strcmp(state->fault_command, command) != 0))
        return CADDONS_OK;
    if (state->fault_mode == SENSOR_FAULT_DELAY)
        sleep_ms(state->fault_delay_ms);
    if (state->fault_mode == SENSOR_FAULT_ERROR)
        return CADDONS_ERR_INTERNAL;
    return CADDONS_OK;
}

static int get_temperature_command(const char *arguments_json,
                                   char *result_json, size_t result_size,
                                   void *user_data)
{
    sensor_node_state_t *state = user_data;
    cJSON *arguments = parse_exact_json(arguments_json);
    int length;
    int rc;
    if (!arguments || !cJSON_IsObject(arguments) || arguments->child) {
        cJSON_Delete(arguments);
        return CADDONS_ERR_INVALID;
    }
    cJSON_Delete(arguments);
    rc = apply_fault(state, "get_temperature");
    if (rc != CADDONS_OK) return rc;
    length = snprintf(result_json, result_size,
                      "{\"temperature_c\":%.1f,\"unit\":\"C\"}",
                      state->temperature_c);
    return length < 0 || (size_t)length >= result_size
        ? CADDONS_ERR_LIMIT : CADDONS_OK;
}

static bool valid_speed(const char *speed)
{
    return speed && (strcmp(speed, "low") == 0
                     || strcmp(speed, "medium") == 0
                     || strcmp(speed, "high") == 0
                     || strcmp(speed, "auto") == 0);
}

static int set_fan_command(const char *arguments_json,
                           char *result_json, size_t result_size,
                           void *user_data)
{
    sensor_node_state_t *state = user_data;
    cJSON *arguments = parse_exact_json(arguments_json);
    cJSON *item;
    cJSON *child;
    const char *speed = NULL;
    bool saw_on = false;
    bool saw_speed = false;
    bool on;
    int length;
    int rc;
    if (!arguments || !cJSON_IsObject(arguments)) {
        cJSON_Delete(arguments);
        return CADDONS_ERR_INVALID;
    }
    for (child = arguments->child; child; child = child->next) {
        if (!child->string) {
            cJSON_Delete(arguments);
            return CADDONS_ERR_INVALID;
        }
        if (strcmp(child->string, "on") == 0) {
            if (saw_on) {
                cJSON_Delete(arguments);
                return CADDONS_ERR_INVALID;
            }
            saw_on = true;
        } else if (strcmp(child->string, "speed") == 0) {
            if (saw_speed) {
                cJSON_Delete(arguments);
                return CADDONS_ERR_INVALID;
            }
            saw_speed = true;
        } else {
            cJSON_Delete(arguments);
            return CADDONS_ERR_INVALID;
        }
    }
    item = cJSON_GetObjectItemCaseSensitive(arguments, "on");
    if (!cJSON_IsBool(item)) {
        cJSON_Delete(arguments);
        return CADDONS_ERR_INVALID;
    }
    on = cJSON_IsTrue(item);
    item = cJSON_GetObjectItemCaseSensitive(arguments, "speed");
    if (item) {
        speed = cJSON_GetStringValue(item);
        if (!valid_speed(speed)) {
            cJSON_Delete(arguments);
            return CADDONS_ERR_INVALID;
        }
    }
    rc = apply_fault(state, "set_fan");
    if (rc != CADDONS_OK) {
        cJSON_Delete(arguments);
        return rc;
    }
    state->fan_on = on;
    if (speed) copy_text(state->fan_speed, sizeof(state->fan_speed), speed, true);
    cJSON_Delete(arguments);
    length = snprintf(result_json, result_size,
                      "{\"on\":%s,\"speed\":\"%s\"}",
                      state->fan_on ? "true" : "false", state->fan_speed);
    return length < 0 || (size_t)length >= result_size
        ? CADDONS_ERR_LIMIT : CADDONS_OK;
}

static void init_command(caddons_node_command_entry_t *entry,
                         const char *name, const char *description,
                         const char *schema, caddons_tool_risk_t risk,
                         uint32_t timeout_ms, caddons_node_command_fn execute,
                         sensor_node_state_t *state)
{
    memset(entry, 0, sizeof(*entry));
    copy_text(entry->metadata.command, sizeof(entry->metadata.command), name, true);
    copy_text(entry->metadata.description, sizeof(entry->metadata.description),
              description, true);
    copy_text(entry->metadata.input_schema_json,
              sizeof(entry->metadata.input_schema_json), schema, true);
    entry->metadata.risk = risk;
    entry->metadata.timeout_ms = timeout_ms;
    entry->execute = execute;
    entry->user_data = state;
}

static size_t build_commands(sensor_profile_t profile,
                             caddons_node_command_entry_t *commands,
                             sensor_node_state_t *state)
{
    size_t count = 0;
    if (profile != SENSOR_PROFILE_FAN) {
        init_command(&commands[count++], "get_temperature",
                     "Read the current sensor temperature in degrees Celsius.",
                     "{\"type\":\"object\",\"properties\":{},"
                     "\"additionalProperties\":false}",
                     CADDONS_TOOL_RISK_READ_ONLY, 2000,
                     get_temperature_command, state);
    }
    if (profile != SENSOR_PROFILE_TEMPERATURE) {
        init_command(&commands[count++], "set_fan",
                     "Turn the fan on or off and optionally set its speed.",
                     "{\"type\":\"object\",\"properties\":{"
                     "\"on\":{\"type\":\"boolean\"},"
                     "\"speed\":{\"type\":\"string\",\"enum\":["
                     "\"low\",\"medium\",\"high\",\"auto\"]}},"
                     "\"required\":[\"on\"],\"additionalProperties\":false}",
                     CADDONS_TOOL_RISK_SIDE_EFFECT, 3000,
                     set_fan_command, state);
    }
    return count;
}

static const char *state_name(caddons_node_client_state_t state)
{
    switch (state) {
    case CADDONS_NODE_DISCONNECTED: return "disconnected";
    case CADDONS_NODE_CONNECTING: return "connecting";
    case CADDONS_NODE_WS_UP: return "ws-up";
    case CADDONS_NODE_CHALLENGED: return "challenged";
    case CADDONS_NODE_REGISTERED: return "registered";
    case CADDONS_NODE_STOPPING: return "stopping";
    default: return "unknown";
    }
}

static void state_changed(caddons_node_client_state_t state, int reason,
                          void *user_data)
{
    (void)user_data;
    syslog(LOG_INFO, "sensor_node: state=%s reason=%s(%d)\n",
           state_name(state), caddons_error_code(reason), reason);
}

static void stop_signal(int signal_number)
{
    (void)signal_number;
    g_stop_requested = 1;
}

int main(int argc, char *argv[])
{
    const char *config_path = argc > 1 ? argv[1] : CONFIG_SENSOR_NODE_CONFIG_PATH;
    sensor_node_config_t config;
    sensor_node_state_t state;
    caddons_node_command_entry_t commands[2];
    caddons_node_client_config_t client_config;
    caddons_ws_transport_config_t transport_config;
    caddons_transport_t *transport = NULL;
    caddons_node_client_t *client = NULL;
    size_t command_count;
    int rc;

    g_stop_requested = 0;
    if (argc > 2) {
        fprintf(stderr, "usage: sensor_node [config.json]\n");
        return EXIT_FAILURE;
    }
    rc = load_config(config_path, &config);
    if (rc != CADDONS_OK) {
        fprintf(stderr, "sensor_node: invalid config %s: %s (%d)\n",
                config_path, caddons_error_code(rc), rc);
        return EXIT_FAILURE;
    }
    memset(&state, 0, sizeof(state));
    state.temperature_c = config.temperature_c;
    strcpy(state.fan_speed, "auto");
    strcpy(state.fault_command, config.fault_command);
    state.fault_mode = config.fault_mode;
    state.fault_delay_ms = config.fault_delay_ms;
    command_count = build_commands(config.profile, commands, &state);

    memset(&transport_config, 0, sizeof(transport_config));
    transport_config.max_peers = 1;
    transport = caddons_ws_transport_create(&transport_config);
    if (!transport) {
        fprintf(stderr, "sensor_node: failed to create WebSocket transport\n");
        secure_clear(&config, sizeof(config));
        return EXIT_FAILURE;
    }
    memset(&client_config, 0, sizeof(client_config));
    client_config.transport = transport;
    client_config.endpoint = config.endpoint;
    client_config.auth_token = config.auth_token;
    client_config.node_id = config.node_id;
    client_config.display_name = config.display_name;
    client_config.platform = "openvela";
    client_config.device_family = "sensor-node-demo";
    client_config.version = "0.1.0";
    client_config.commands = commands;
    client_config.command_count = command_count;
    client_config.state_fn = state_changed;
    client = caddons_node_client_create(&client_config);
    secure_clear(config.auth_token, sizeof(config.auth_token));
    if (!client) {
        fprintf(stderr, "sensor_node: invalid Node client configuration\n");
        caddons_ws_transport_destroy(transport);
        secure_clear(&config, sizeof(config));
        return EXIT_FAILURE;
    }
    signal(SIGINT, stop_signal);
    signal(SIGTERM, stop_signal);
    printf("sensor_node: node=%s endpoint=%s commands=%u config=%s\n",
           config.node_id, config.endpoint, (unsigned int)command_count,
           config_path);
    rc = caddons_node_client_start(client);
    if (rc != CADDONS_OK) {
        fprintf(stderr, "sensor_node: start failed: %s (%d)\n",
                caddons_error_code(rc), rc);
        caddons_node_client_destroy(client);
        caddons_ws_transport_destroy(transport);
        secure_clear(&config, sizeof(config));
        return EXIT_FAILURE;
    }
    while (!g_stop_requested) sleep(1);
    caddons_node_client_stop(client);
    caddons_node_client_destroy(client);
    caddons_ws_transport_destroy(transport);
    secure_clear(&config, sizeof(config));
    printf("sensor_node: stopped\n");
    return EXIT_SUCCESS;
}
