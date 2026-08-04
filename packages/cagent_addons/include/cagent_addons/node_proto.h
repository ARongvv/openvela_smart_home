/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: OpenClaw Node 协议帧编解码（纯协议层，无平台依赖）。
 *
 * 实现三种帧类型（evt / req / res）、ID 生成与工具名清洗，
 * 帧语义对齐 openvela packages/ai_agent 的 node 实现。
 * 本头文件不依赖 cAGENT，也不依赖 NuttX 头文件。
 *
 * 骨架状态：接口待实现。见 docs/cagent-addons-design.md §5.2。
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* TODO(P1): 帧类型枚举（EVT/REQ/RES）、编解码结构体与函数声明 */

#ifdef __cplusplus
}
#endif
