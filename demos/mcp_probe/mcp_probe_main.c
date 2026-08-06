/* SPDX-License-Identifier: Apache-2.0 */
/** Minimal device-side MCP discovery probe without LVGL or Node. */

#include "smart_home_mcp_bridge.h"

#include <agent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef CONFIG_SMART_HOME_MCP_PROBE_TIMEOUT_MS
#define CONFIG_SMART_HOME_MCP_PROBE_TIMEOUT_MS 30000
#endif

int main(int argc, char *argv[])
{
    smart_home_mcp_bridge_t *bridge = NULL;
    pthread_mutex_t agent_mutex;
    agent_t *agent = NULL;
    smart_home_mcp_state_t state = SMART_HOME_MCP_STATE_FAILED;
    int last_error = AGENT_OK;
    int rc;

    (void)argv;

    if (argc > 1) {
        printf("usage: mcp_probe\n");
        return EXIT_FAILURE;
    }

    printf("=== MCP Device Probe ===\n");
    printf("starting without LVGL, Node gateway, or model provider\n");

    if (pthread_mutex_init(&agent_mutex, NULL) != 0) {
        fprintf(stderr, "mcp_probe: agent mutex init failed\n");
        return EXIT_FAILURE;
    }
    agent = agent_create_simple("mcp-probe", "MCP protocol probe");
    if (!agent) {
        fprintf(stderr, "mcp_probe: agent create failed\n");
        pthread_mutex_destroy(&agent_mutex);
        return EXIT_FAILURE;
    }

    rc = smart_home_mcp_bridge_start(&bridge, agent, &agent_mutex);
    if (rc != AGENT_OK) {
        fprintf(stderr, "mcp_probe: bridge setup failed: %d\n", rc);
        agent_destroy(agent);
        pthread_mutex_destroy(&agent_mutex);
        return EXIT_FAILURE;
    }

    printf("bridge ready; requesting initialize/tools/list\n");
    rc = smart_home_mcp_bridge_request_discover(bridge);
    if (rc == AGENT_OK) {
        rc = smart_home_mcp_bridge_wait_ready(
            bridge, CONFIG_SMART_HOME_MCP_PROBE_TIMEOUT_MS);
    }
    (void)smart_home_mcp_bridge_get_state(bridge, &state, &last_error);

    if (state == SMART_HOME_MCP_STATE_READY) {
        printf("PASS: MCP discovery and catalog mutation completed\n");
        rc = AGENT_OK;
    } else {
        printf("FAIL: MCP state=%d error=%d request=%d\n",
               state, last_error, rc);
    }

    smart_home_mcp_bridge_stop(&bridge);
    agent_destroy(agent);
    pthread_mutex_destroy(&agent_mutex);
    return rc == AGENT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
