/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: node 角色客户端（协议层，不依赖 cAGENT）。
 *
 * 连接 gateway（TCP + WebSocket upgrade），响应 connect.challenge
 * 完成握手注册，将 node.invoke 分发到应用注册的本地命令表。
 * 用于 demos/sensor_node 等无 LLM 的被控设备。
 *
 * 骨架状态：接口待实现。见 docs/cagent-addons-design.md §5.3。
 */

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* TODO(P1): caddons 前缀配置结构体（gateway host/port/token）、
 * 命令表项结构体（command + handler）、start/stop API 声明 */

#ifdef __cplusplus
}
#endif
