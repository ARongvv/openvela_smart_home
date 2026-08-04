/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: OpenClaw Node 帧编解码（协议层）。
 *
 * evt/req/res 三种帧、connect/hello-ok/node.invoke 语义、
 * ID 生成、[a-zA-Z0-9_-] 名字清洗。JSON 使用 cJSON。
 * 帧格式对齐 openvela packages/ai_agent src/node/。
 *
 * 骨架状态：实现待补（P1）。见 docs/cagent-addons-design.md §5.2。
 */
