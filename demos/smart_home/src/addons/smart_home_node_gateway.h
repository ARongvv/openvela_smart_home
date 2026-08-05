/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <pthread.h>

#include <agent.h>

typedef struct smart_home_node_gateway smart_home_node_gateway_t;

/*
 * Starts the trusted Node gateway and its catalog-mutation worker.  The
 * caller retains ownership of agent_mutex; every registry mutation is made
 * while that mutex is held, so it is serialized with agent_run().
 */
int smart_home_node_gateway_start(smart_home_node_gateway_t **gateway_out,
                                  agent_t *agent,
                                  pthread_mutex_t *agent_mutex);

/* Stop transport first, drain queued unregister operations, then free state. */
void smart_home_node_gateway_stop(smart_home_node_gateway_t **gateway_ptr);
