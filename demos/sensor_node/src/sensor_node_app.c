/* SPDX-License-Identifier: Apache-2.0 */

#include "sensor_node_app.h"

#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#include "cagent_addons/errors.h"
#include "cagent_addons/node_client.h"
#include "cagent_addons/ws_transport.h"
#include "sensor_node_config.h"
#include "sensor_node_device.h"
#include "sensor_node_tools.h"

struct sensor_node_app {
    sensor_node_config_t config;
    sensor_node_device_t device;
    sensor_node_tools_t tools;
    caddons_transport_t *transport;
    caddons_node_client_t *client;
};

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

sensor_node_app_t *sensor_node_app_create(const char *config_path,
                                          int *error_out)
{
    caddons_node_client_config_t client_config;
    caddons_ws_transport_config_t transport_config;
    sensor_node_app_t *app;
    int rc;
    if (error_out) *error_out = CADDONS_ERR_INVALID;
    if (!config_path) return NULL;
    app = calloc(1, sizeof(*app));
    if (!app) {
        if (error_out) *error_out = CADDONS_ERR_NOMEM;
        return NULL;
    }
    rc = sensor_node_config_load(config_path, &app->config);
    if (rc != CADDONS_OK) goto fail;
    sensor_node_device_init(&app->device, app->config.temperature_c,
                            &app->config.fault);
    rc = sensor_node_tools_init(&app->tools, app->config.profile,
                                &app->device);
    if (rc != CADDONS_OK) goto fail;

    memset(&transport_config, 0, sizeof(transport_config));
    transport_config.max_peers = 1;
    app->transport = caddons_ws_transport_create(&transport_config);
    if (!app->transport) {
        rc = CADDONS_ERR_NOMEM;
        goto fail;
    }
    memset(&client_config, 0, sizeof(client_config));
    client_config.transport = app->transport;
    client_config.endpoint = app->config.endpoint;
    client_config.auth_token = app->config.auth_token;
    client_config.node_id = app->config.node_id;
    client_config.display_name = app->config.display_name;
    client_config.platform = "openvela";
    client_config.device_family = "sensor-node-demo";
    client_config.version = "0.1.0";
    client_config.commands = sensor_node_tools_entries(&app->tools);
    client_config.command_count = sensor_node_tools_count(&app->tools);
    client_config.state_fn = state_changed;
    app->client = caddons_node_client_create(&client_config);
    sensor_node_config_clear_secret(&app->config);
    if (!app->client) {
        rc = CADDONS_ERR_INVALID;
        goto fail;
    }
    if (error_out) *error_out = CADDONS_OK;
    return app;

fail:
    if (error_out) *error_out = rc;
    sensor_node_app_destroy(app);
    return NULL;
}

int sensor_node_app_start(sensor_node_app_t *app)
{
    if (!app || !app->client) return CADDONS_ERR_INVALID;
    return caddons_node_client_start(app->client);
}

int sensor_node_app_stop(sensor_node_app_t *app)
{
    if (!app || !app->client) return CADDONS_ERR_INVALID;
    return caddons_node_client_stop(app->client);
}

void sensor_node_app_destroy(sensor_node_app_t *app)
{
    if (!app) return;
    if (app->client) caddons_node_client_destroy(app->client);
    if (app->transport) caddons_ws_transport_destroy(app->transport);
    sensor_node_config_clear(&app->config);
    memset(&app->device, 0, sizeof(app->device));
    memset(&app->tools, 0, sizeof(app->tools));
    free(app);
}

const char *sensor_node_app_node_id(const sensor_node_app_t *app)
{
    return app ? app->config.node_id : NULL;
}

const char *sensor_node_app_endpoint(const sensor_node_app_t *app)
{
    return app ? app->config.endpoint : NULL;
}

size_t sensor_node_app_command_count(const sensor_node_app_t *app)
{
    return app ? sensor_node_tools_count(&app->tools) : 0;
}
