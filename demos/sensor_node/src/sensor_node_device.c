/* SPDX-License-Identifier: Apache-2.0 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "sensor_node_device.h"

#include <errno.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#include "cagent_addons/errors.h"

static void sleep_ms(uint32_t milliseconds)
{
    struct timespec request;
    struct timespec remaining;
    request.tv_sec = milliseconds / 1000u;
    request.tv_nsec = (long)(milliseconds % 1000u) * 1000000L;
    while (nanosleep(&request, &remaining) != 0 && errno == EINTR)
        request = remaining;
}

static int apply_fault(const sensor_node_device_t *device,
                       sensor_node_fault_target_t operation)
{
    if (device->fault.mode == SENSOR_NODE_FAULT_NONE
        || (device->fault.target != SENSOR_NODE_FAULT_ALL
            && device->fault.target != operation))
        return CADDONS_OK;
    if (device->fault.mode == SENSOR_NODE_FAULT_DELAY)
        sleep_ms(device->fault.delay_ms);
    if (device->fault.mode == SENSOR_NODE_FAULT_ERROR)
        return CADDONS_ERR_INTERNAL;
    return CADDONS_OK;
}

void sensor_node_device_init(sensor_node_device_t *device,
                             double temperature_c,
                             const sensor_node_fault_config_t *fault)
{
    if (!device) return;
    memset(device, 0, sizeof(*device));
    device->temperature_c = temperature_c;
    device->fan_speed = SENSOR_NODE_FAN_AUTO;
    if (fault) device->fault = *fault;
}

int sensor_node_device_get_temperature(sensor_node_device_t *device,
                                       double *temperature_c)
{
    int rc;
    if (!device || !temperature_c) return CADDONS_ERR_INVALID;
    rc = apply_fault(device, SENSOR_NODE_FAULT_GET_TEMPERATURE);
    if (rc != CADDONS_OK) return rc;
    *temperature_c = device->temperature_c;
    return CADDONS_OK;
}

int sensor_node_device_set_fan(sensor_node_device_t *device, bool on,
                               const sensor_node_fan_speed_t *speed)
{
    int rc;
    if (!device || (speed && (*speed < SENSOR_NODE_FAN_LOW
                              || *speed > SENSOR_NODE_FAN_AUTO)))
        return CADDONS_ERR_INVALID;
    rc = apply_fault(device, SENSOR_NODE_FAULT_SET_FAN);
    if (rc != CADDONS_OK) return rc;
    device->fan_on = on;
    if (speed) device->fan_speed = *speed;
    return CADDONS_OK;
}

bool sensor_node_device_fan_is_on(const sensor_node_device_t *device)
{
    return device && device->fan_on;
}

sensor_node_fan_speed_t sensor_node_device_fan_speed(
    const sensor_node_device_t *device)
{
    return device ? device->fan_speed : SENSOR_NODE_FAN_AUTO;
}

int sensor_node_fan_speed_parse(const char *text,
                                sensor_node_fan_speed_t *speed)
{
    if (!text || !speed) return CADDONS_ERR_INVALID;
    if (strcmp(text, "low") == 0)
        *speed = SENSOR_NODE_FAN_LOW;
    else if (strcmp(text, "medium") == 0)
        *speed = SENSOR_NODE_FAN_MEDIUM;
    else if (strcmp(text, "high") == 0)
        *speed = SENSOR_NODE_FAN_HIGH;
    else if (strcmp(text, "auto") == 0)
        *speed = SENSOR_NODE_FAN_AUTO;
    else
        return CADDONS_ERR_INVALID;
    return CADDONS_OK;
}

const char *sensor_node_fan_speed_name(sensor_node_fan_speed_t speed)
{
    switch (speed) {
    case SENSOR_NODE_FAN_LOW: return "low";
    case SENSOR_NODE_FAN_MEDIUM: return "medium";
    case SENSOR_NODE_FAN_HIGH: return "high";
    case SENSOR_NODE_FAN_AUTO: return "auto";
    default: return "auto";
    }
}
