/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "cagent_addons/errors.h"
#include "sensor_node_device.h"
#include "sensor_node_tools.h"

static int invoke(const sensor_node_tools_t *tools, const char *name,
                  const char *arguments, char *result, size_t result_size)
{
    const caddons_node_command_entry_t *entry =
        sensor_node_tools_find(tools, name);
    assert(entry != NULL);
    return entry->execute(arguments, result, result_size, entry->user_data);
}

static void test_profiles_and_metadata(void)
{
    sensor_node_device_t device;
    sensor_node_tools_t tools;
    sensor_node_device_init(&device, 29.1, NULL);
    assert(sensor_node_tools_init(&tools, SENSOR_NODE_PROFILE_TEMPERATURE,
                                  &device) == CADDONS_OK);
    assert(sensor_node_tools_count(&tools) == 1);
    assert(sensor_node_tools_find(&tools, "get_temperature") != NULL);
    assert(sensor_node_tools_find(&tools, "set_fan") == NULL);
    assert(sensor_node_tools_init(&tools, SENSOR_NODE_PROFILE_FAN, &device)
           == CADDONS_OK);
    assert(sensor_node_tools_count(&tools) == 1);
    assert(sensor_node_tools_find(&tools, "get_temperature") == NULL);
    assert(sensor_node_tools_find(&tools, "set_fan") != NULL);
    assert(sensor_node_tools_init(&tools, SENSOR_NODE_PROFILE_COMBINED,
                                  &device) == CADDONS_OK);
    assert(sensor_node_tools_count(&tools) == 2);
    assert(strstr(tools.entries[0].metadata.input_schema_json,
                  "additionalProperties") != NULL);
    assert(tools.entries[0].metadata.risk == CADDONS_TOOL_RISK_READ_ONLY);
    assert(tools.entries[1].metadata.risk == CADDONS_TOOL_RISK_SIDE_EFFECT);
}

static void test_temperature_tool(void)
{
    sensor_node_device_t device;
    sensor_node_tools_t tools;
    char result[128];
    sensor_node_device_init(&device, 29.1, NULL);
    assert(sensor_node_tools_init(&tools, SENSOR_NODE_PROFILE_COMBINED,
                                  &device) == CADDONS_OK);
    assert(invoke(&tools, "get_temperature", "{}", result, sizeof(result))
           == CADDONS_OK);
    assert(strcmp(result, "{\"temperature_c\":29.1,\"unit\":\"C\"}") == 0);
    assert(invoke(&tools, "get_temperature", "{\"extra\":1}", result,
                  sizeof(result)) == CADDONS_ERR_INVALID);
}

static void test_fan_tool(void)
{
    sensor_node_device_t device;
    sensor_node_tools_t tools;
    char result[128];
    sensor_node_device_init(&device, 26.5, NULL);
    assert(sensor_node_tools_init(&tools, SENSOR_NODE_PROFILE_COMBINED,
                                  &device) == CADDONS_OK);
    assert(invoke(&tools, "set_fan", "{\"on\":true,\"speed\":\"medium\"}",
                  result, sizeof(result)) == CADDONS_OK);
    assert(strcmp(result, "{\"on\":true,\"speed\":\"medium\"}") == 0);
    assert(invoke(&tools, "set_fan", "{\"on\":false}", result,
                  sizeof(result)) == CADDONS_OK);
    assert(strcmp(result, "{\"on\":false,\"speed\":\"medium\"}") == 0);
    assert(invoke(&tools, "set_fan", "{\"on\":true,\"speed\":\"turbo\"}",
                  result, sizeof(result)) == CADDONS_ERR_INVALID);
    assert(invoke(&tools, "set_fan", "{\"on\":true,\"extra\":1}", result,
                  sizeof(result)) == CADDONS_ERR_INVALID);
}

static void test_fault_propagation(void)
{
    sensor_node_fault_config_t fault = {
        .mode = SENSOR_NODE_FAULT_ERROR,
        .target = SENSOR_NODE_FAULT_GET_TEMPERATURE,
    };
    sensor_node_device_t device;
    sensor_node_tools_t tools;
    char result[128];
    sensor_node_device_init(&device, 26.5, &fault);
    assert(sensor_node_tools_init(&tools, SENSOR_NODE_PROFILE_COMBINED,
                                  &device) == CADDONS_OK);
    assert(invoke(&tools, "get_temperature", "{}", result, sizeof(result))
           == CADDONS_ERR_INTERNAL);
    assert(invoke(&tools, "set_fan", "{\"on\":true}", result,
                  sizeof(result)) == CADDONS_OK);
}

int main(void)
{
    test_profiles_and_metadata();
    test_temperature_tool();
    test_fan_tool();
    test_fault_propagation();
    puts("sensor_node tool tests passed");
    return 0;
}
