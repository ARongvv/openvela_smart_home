/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SENSOR_NODE_FAULT_NONE = 0,
    SENSOR_NODE_FAULT_DELAY,
    SENSOR_NODE_FAULT_ERROR,
} sensor_node_fault_mode_t;

typedef enum {
    SENSOR_NODE_FAULT_ALL = 0,
    SENSOR_NODE_FAULT_GET_TEMPERATURE,
    SENSOR_NODE_FAULT_SET_FAN,
} sensor_node_fault_target_t;

typedef struct {
    sensor_node_fault_mode_t mode;
    sensor_node_fault_target_t target;
    uint32_t delay_ms;
} sensor_node_fault_config_t;

typedef enum {
    SENSOR_NODE_FAN_LOW = 0,
    SENSOR_NODE_FAN_MEDIUM,
    SENSOR_NODE_FAN_HIGH,
    SENSOR_NODE_FAN_AUTO,
} sensor_node_fan_speed_t;

typedef struct {
    double temperature_c;
    bool fan_on;
    sensor_node_fan_speed_t fan_speed;
    sensor_node_fault_config_t fault;
} sensor_node_device_t;

/* The Node client serializes handlers, so this demo device is single-owner. */
void sensor_node_device_init(sensor_node_device_t *device,
                             double temperature_c,
                             const sensor_node_fault_config_t *fault);
int sensor_node_device_get_temperature(sensor_node_device_t *device,
                                       double *temperature_c);
int sensor_node_device_set_fan(sensor_node_device_t *device, bool on,
                               const sensor_node_fan_speed_t *speed);
bool sensor_node_device_fan_is_on(const sensor_node_device_t *device);
sensor_node_fan_speed_t sensor_node_device_fan_speed(
    const sensor_node_device_t *device);
int sensor_node_fan_speed_parse(const char *text,
                                sensor_node_fan_speed_t *speed);
const char *sensor_node_fan_speed_name(sensor_node_fan_speed_t speed);
