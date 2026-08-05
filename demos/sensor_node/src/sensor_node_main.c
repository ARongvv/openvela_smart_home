/* SPDX-License-Identifier: Apache-2.0 */

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "cagent_addons/errors.h"
#include "sensor_node_app.h"

#ifndef CONFIG_SENSOR_NODE_CONFIG_PATH
#define CONFIG_SENSOR_NODE_CONFIG_PATH "/data/sensor_node.json"
#endif

static volatile sig_atomic_t g_stop_requested;

static void stop_signal(int signal_number)
{
    (void)signal_number;
    g_stop_requested = 1;
}

int main(int argc, char *argv[])
{
    const char *config_path = argc > 1 ? argv[1] : CONFIG_SENSOR_NODE_CONFIG_PATH;
    sensor_node_app_t *app;
    int rc;
    g_stop_requested = 0;
    if (argc > 2) {
        fprintf(stderr, "usage: sensor_node [config.json]\n");
        return EXIT_FAILURE;
    }
    app = sensor_node_app_create(config_path, &rc);
    if (!app) {
        fprintf(stderr, "sensor_node: invalid config or initialization failed "
                        "for %s: %s (%d)\n",
                config_path, caddons_error_code(rc), rc);
        return EXIT_FAILURE;
    }
    signal(SIGINT, stop_signal);
    signal(SIGTERM, stop_signal);
    printf("sensor_node: node=%s endpoint=%s commands=%u config=%s\n",
           sensor_node_app_node_id(app), sensor_node_app_endpoint(app),
           (unsigned int)sensor_node_app_command_count(app), config_path);
    rc = sensor_node_app_start(app);
    if (rc != CADDONS_OK) {
        fprintf(stderr, "sensor_node: start failed: %s (%d)\n",
                caddons_error_code(rc), rc);
        sensor_node_app_destroy(app);
        return EXIT_FAILURE;
    }
    while (!g_stop_requested) sleep(1);
    sensor_node_app_stop(app);
    sensor_node_app_destroy(app);
    printf("sensor_node: stopped\n");
    return EXIT_SUCCESS;
}
