/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stddef.h>

typedef struct sensor_node_app sensor_node_app_t;

sensor_node_app_t *sensor_node_app_create(const char *config_path,
                                          int *error_out);
int sensor_node_app_start(sensor_node_app_t *app);
int sensor_node_app_stop(sensor_node_app_t *app);
void sensor_node_app_destroy(sensor_node_app_t *app);
const char *sensor_node_app_node_id(const sensor_node_app_t *app);
const char *sensor_node_app_endpoint(const sensor_node_app_t *app);
size_t sensor_node_app_command_count(const sensor_node_app_t *app);
