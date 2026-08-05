/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cagent_addons/errors.h"
#include "sensor_node_config.h"

static int parse(const char *json, sensor_node_config_t *config)
{
    return sensor_node_config_parse(json, strlen(json), config);
}

static void test_valid_combined_config(void)
{
    static const char json[] =
        "{\"version\":1,\"endpoint\":\"ws://127.0.0.1:18790/\","
        "\"auth_token\":\"test-secret\",\"node_id\":\"living_sensor\","
        "\"display_name\":\"Living room\",\"profile\":\"combined\","
        "\"temperature_c\":29.1,\"fault\":{\"command\":\"set_fan\","
        "\"mode\":\"delay\",\"delay_ms\":20}}";
    sensor_node_config_t config;
    assert(parse(json, &config) == CADDONS_OK);
    assert(strcmp(config.endpoint, "ws://127.0.0.1:18790/") == 0);
    assert(strcmp(config.auth_token, "test-secret") == 0);
    assert(strcmp(config.node_id, "living_sensor") == 0);
    assert(strcmp(config.display_name, "Living room") == 0);
    assert(config.profile == SENSOR_NODE_PROFILE_COMBINED);
    assert(fabs(config.temperature_c - 29.1) < 0.001);
    assert(config.fault.mode == SENSOR_NODE_FAULT_DELAY);
    assert(config.fault.target == SENSOR_NODE_FAULT_SET_FAN);
    assert(config.fault.delay_ms == 20);
    sensor_node_config_clear(&config);
}

static void test_defaults(void)
{
    static const char json[] =
        "{\"version\":1,\"endpoint\":\"ws://host:18790\","
        "\"auth_token\":\"token\",\"node_id\":\"sensor_1\"}";
    sensor_node_config_t config;
    assert(parse(json, &config) == CADDONS_OK);
    assert(strcmp(config.display_name, "sensor_1") == 0);
    assert(config.profile == SENSOR_NODE_PROFILE_COMBINED);
    assert(fabs(config.temperature_c - 26.5) < 0.001);
    assert(config.fault.mode == SENSOR_NODE_FAULT_NONE);
    assert(config.fault.target == SENSOR_NODE_FAULT_ALL);
    sensor_node_config_clear(&config);
}

static void test_invalid_configs(void)
{
    sensor_node_config_t config;
    assert(parse("{\"version\":2,\"endpoint\":\"ws://host\","
                 "\"auth_token\":\"token\",\"node_id\":\"sensor\"}",
                 &config) == CADDONS_ERR_VERSION);
    assert(parse("{\"version\":1,\"endpoint\":\"wss://host\","
                 "\"auth_token\":\"token\",\"node_id\":\"sensor\"}",
                 &config) == CADDONS_ERR_INVALID);
    assert(parse("{\"version\":1,\"endpoint\":\"ws://host\","
                 "\"node_id\":\"sensor\"}",
                 &config) == CADDONS_ERR_INVALID);
    assert(parse("{\"version\":1,\"endpoint\":\"ws://host\","
                 "\"auth_token\":\"token\",\"node_id\":\"bad id\"}",
                 &config) == CADDONS_ERR_INVALID);
    assert(parse("{\"version\":1,\"endpoint\":\"ws://host\","
                 "\"auth_token\":\"token\",\"node_id\":\"fan\","
                 "\"profile\":\"fan\",\"fault\":{"
                 "\"command\":\"get_temperature\",\"mode\":\"error\"}}",
                 &config) == CADDONS_ERR_INVALID);
    assert(parse("{\"version\":1} trailing", &config)
           == CADDONS_ERR_PARSE);
}

int main(void)
{
    test_valid_combined_config();
    test_defaults();
    test_invalid_configs();
    puts("sensor_node config tests passed");
    return 0;
}
