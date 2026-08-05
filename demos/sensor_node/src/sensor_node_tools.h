/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stddef.h>

#include "cagent_addons/node_client.h"

#include "sensor_node_config.h"
#include "sensor_node_device.h"

#define SENSOR_NODE_MAX_COMMANDS 2

typedef struct {
    caddons_node_command_entry_t entries[SENSOR_NODE_MAX_COMMANDS];
    size_t count;
} sensor_node_tools_t;

int sensor_node_tools_init(sensor_node_tools_t *tools,
                           sensor_node_profile_t profile,
                           sensor_node_device_t *device);
const caddons_node_command_entry_t *sensor_node_tools_entries(
    const sensor_node_tools_t *tools);
size_t sensor_node_tools_count(const sensor_node_tools_t *tools);
const caddons_node_command_entry_t *sensor_node_tools_find(
    const sensor_node_tools_t *tools, const char *command);
