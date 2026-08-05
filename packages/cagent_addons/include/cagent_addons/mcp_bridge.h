/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "cagent_addons/remote_tool.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct caddons_mcp_bridge caddons_mcp_bridge_t;

typedef int (*caddons_http_request_fn)(void *http_context,
                                       const char *method,
                                       const char *host,
                                       uint16_t port,
                                       const char *path,
                                       const char *authorization,
                                       const char *request_body,
                                       uint64_t deadline_ms,
                                       int *http_status,
                                       char *response_body,
                                       size_t response_size,
                                       size_t *response_len);

typedef struct {
    const char *host;
    uint16_t port;
    const char *service_token;
    caddons_remote_catalog_t *catalog;
    caddons_http_request_fn http_request;
    void *http_context;
    uint32_t refresh_interval_ms;
    uint32_t request_timeout_ms;
} caddons_mcp_bridge_config_t;

caddons_mcp_bridge_t *caddons_mcp_bridge_create(
    const caddons_mcp_bridge_config_t *config);
int caddons_mcp_bridge_start(caddons_mcp_bridge_t *bridge);
int caddons_mcp_bridge_refresh(caddons_mcp_bridge_t *bridge,
                               uint64_t deadline_ms);
int caddons_mcp_bridge_stop(caddons_mcp_bridge_t *bridge);
void caddons_mcp_bridge_destroy(caddons_mcp_bridge_t *bridge);

#ifdef __cplusplus
}
#endif
