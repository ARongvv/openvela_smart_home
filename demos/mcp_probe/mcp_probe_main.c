/* SPDX-License-Identifier: Apache-2.0 */
/** Minimal device-side MCP discovery probe without LVGL or Node. */

#include "smart_home_mcp_bridge.h"

#include <agent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>

#ifndef CONFIG_SMART_HOME_MCP_PROBE_TIMEOUT_MS
#define CONFIG_SMART_HOME_MCP_PROBE_TIMEOUT_MS 30000
#endif

static void probe_diag(const char *format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    vfprintf(stdout, format, arguments);
    va_end(arguments);
    fputc('\n', stdout);
    fflush(stdout);
}

int main(int argc, char *argv[])
{
    smart_home_mcp_bridge_t *bridge = NULL;
    pthread_mutex_t agent_mutex;
    agent_t *agent = NULL;
    smart_home_mcp_state_t state = SMART_HOME_MCP_STATE_FAILED;
    uint32_t wait_timeout_ms = CONFIG_SMART_HOME_MCP_PROBE_TIMEOUT_MS;
    int last_error = AGENT_OK;
    int rc;

    (void)argv;

    if (argc > 1) {
        printf("usage: mcp_probe\n");
        return EXIT_FAILURE;
    }

    probe_diag("=== MCP Device Probe ===");
    probe_diag("starting without LVGL, Node gateway, or model provider");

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

    probe_diag("bridge ready; requesting initialize/tools/list");
    rc = smart_home_mcp_bridge_request_discover(bridge);
    probe_diag("discover request returned rc=%d", rc);
    if (rc == AGENT_OK) {
        /* Leave a small margin for the worker to publish its final state. */
        if (wait_timeout_ms <= UINT32_MAX - 5000u) {
            wait_timeout_ms += 5000u;
        }
        probe_diag("waiting for discovery completion timeout_ms=%u",
                   wait_timeout_ms);
        rc = smart_home_mcp_bridge_wait_ready(
            bridge, wait_timeout_ms);
        probe_diag("wait_ready returned rc=%d", rc);
    }
    (void)smart_home_mcp_bridge_get_state(bridge, &state, &last_error);
    probe_diag("state=%d last_error=%d", state, last_error);

    if (state == SMART_HOME_MCP_STATE_READY) {
        probe_diag("PASS: MCP discovery and catalog mutation completed");
        rc = AGENT_OK;
    } else {
        probe_diag("FAIL: MCP state=%d error=%d request=%d",
                   state, last_error, rc);
    }

    smart_home_mcp_bridge_stop(&bridge);
    agent_destroy(agent);
    pthread_mutex_destroy(&agent_mutex);
    return rc == AGENT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
