/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: node 角色客户端（协议层，不依赖 cAGENT）。
 *
 * 连接状态机 DISCONNECTED → CONNECTING → WS_UP → CHALLENGED → REGISTERED，
 * 断线退避重连（5s/10s/30s），25s keepalive ping，
 * invoke 查本地命令表执行并回 node.invoke.result。
 *
 * 骨架状态：实现待补（P1）。见 docs/cagent-addons-design.md §5.3。
 */
