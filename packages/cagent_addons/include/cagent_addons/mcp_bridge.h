/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: MCP gateway 桥接客户端（粘合层，依赖 cAGENT public API）。
 *
 * 向主机侧 MCP gateway（scripts/mcp_gateway.py）拉取 allowlist 后的
 * 工具清单（GET /v1/tools），注册为 agent 远程工具
 *（mcp_<server>_<tool>）；调用走 plain HTTP POST /v1/call。
 * 设备端不实现完整 MCP 协议，不保存第三方凭据。
 *
 * 骨架状态：接口待实现。见 docs/cagent-addons-design.md §7。
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* TODO(P3): 配置结构体（gateway_host/gateway_port/agent）、
 * start/stop/refresh API 声明 */

#ifdef __cplusplus
}
#endif
