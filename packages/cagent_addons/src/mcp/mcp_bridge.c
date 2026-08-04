/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: MCP gateway 桥接客户端（粘合层，依赖 cAGENT）。
 *
 * 启动时 GET /v1/tools 拉取 allowlist 清单并注册 mcp_* 工具；
 * 调用走 POST /v1/call（plain HTTP，Content-Length 定界，
 * 手写最小 HTTP/1.1 解析，不引入新 HTTP 库）；
 * gateway 不可达时退化为 0 个 mcp 工具，不影响其余功能。
 *
 * 骨架状态：实现待补（P3）。见 docs/cagent-addons-design.md §7。
 */
