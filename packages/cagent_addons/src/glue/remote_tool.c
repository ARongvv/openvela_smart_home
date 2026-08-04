/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: 远程工具粘合层（B/C 共享，依赖 cAGENT public API）。
 *
 * 远程工具名 → 链路后端路由表；agent_register_tool_simple() /
 * agent_unregister_tool() 动态挂载；结果归一化为
 * {"ok":..., "source":..., "content"|"error":{code,retryable,message}}；
 * 统一超时、并发上限与审计日志。
 *
 * 骨架状态：实现待补（P2）。见 docs/cagent-addons-design.md §6。
 */
