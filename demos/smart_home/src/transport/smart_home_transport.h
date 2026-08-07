/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <agent.h>

/* LAN HTTP transport used by the BOX-3 MVP. The gateway terminates HTTPS. */
int smart_home_gateway_http_post(const agent_http_request_t *request,
                                 agent_http_response_t *response,
                                 void *user_data);

