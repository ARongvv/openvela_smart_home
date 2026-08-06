/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <pthread.h>

#include <agent.h>

typedef struct smart_home_mcp_bridge smart_home_mcp_bridge_t;

/* Starts direct standard-MCP discovery and the catalog mutation worker. */
int smart_home_mcp_bridge_start(smart_home_mcp_bridge_t **bridge_out,
                                agent_t *agent,
                                pthread_mutex_t *agent_mutex);

/* Stops the bridge, drains queued unregister operations, and frees state. */
void smart_home_mcp_bridge_stop(smart_home_mcp_bridge_t **bridge_ptr);
