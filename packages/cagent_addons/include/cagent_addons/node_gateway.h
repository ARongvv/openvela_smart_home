/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: gateway 角色（粘合层，依赖 cAGENT public API）。
 *
 * 监听并接受 node 连接，鉴权（共享 token）后把 node 上报的
 * commands 注册为 agent 远程工具（node_<id>_<command>），
 * invoke 经 pending 表关联结果；node 掉线时注销其全部工具。
 *
 * 骨架状态：接口待实现。见 docs/cagent-addons-design.md §5.4。
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* TODO(P2): 配置结构体（listen_port/auth_token/agent）、
 * start/stop/list/active_count API 声明 */

#ifdef __cplusplus
}
#endif
