/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stddef.h>

#include "cagent_addons/limits.h"

#include "sensor_node_device.h"

#define SENSOR_NODE_CONFIG_VERSION 1
#define SENSOR_NODE_CONFIG_MAX_SIZE 2048
#define SENSOR_NODE_ENDPOINT_SIZE 256
#define SENSOR_NODE_MAX_FAULT_DELAY_MS 60000u

typedef enum {
    SENSOR_NODE_PROFILE_TEMPERATURE = 0,
    SENSOR_NODE_PROFILE_FAN,
    SENSOR_NODE_PROFILE_COMBINED,
} sensor_node_profile_t;

typedef struct {
    char endpoint[SENSOR_NODE_ENDPOINT_SIZE];
    char auth_token[CAGENT_ADDONS_AUTH_TOKEN_MAX_LENGTH + 1];
    char node_id[CAGENT_ADDONS_NODE_ID_SIZE + 1];
    char display_name[CAGENT_ADDONS_MAX_DESCRIPTION_SIZE + 1];
    sensor_node_profile_t profile;
    double temperature_c;
    sensor_node_fault_config_t fault;
} sensor_node_config_t;

int sensor_node_config_parse(const char *json, size_t json_length,
                             sensor_node_config_t *config);
int sensor_node_config_load(const char *path, sensor_node_config_t *config);
void sensor_node_config_clear_secret(sensor_node_config_t *config);
void sensor_node_config_clear(sensor_node_config_t *config);
