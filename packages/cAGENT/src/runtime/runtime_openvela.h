/* SPDX-License-Identifier: Apache-2.0 */
/**
 * openvela/NuttX runtime adapter 公共声明。
 *
 * 当构建启用 CAGENT_RUNTIME_OPENVELA 时，应用代码可调用
 * agent_runtime_openvela_fill() 获取预填充的 agent_runtime_t，
 * 所有 openvela 特定的 include 隔离在 runtime_openvela.c 中。
 *
 * 可移植核心在未编译此文件时仍可正常工作（使用 POSIX fallback）。
 */

#pragma once

#include <cagent/runtime.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * 用 openvela/NuttX 平台回调填充 agent_runtime_t。
 *
 * 已设置的回调不被覆盖（应用层可先设置部分回调再调用此函数）。
 * 未使用的字段保持 NULL（由 agent_runtime_fill_defaults 补 POSIX fallback）。
 *
 * 实现的回调：
 *   - malloc_fn / free_fn: 标准 C 库
 *   - now_ms: clock_gettime(CLOCK_MONOTONIC)
 *   - sleep_ms: usleep
 *   - log: syslog
 *   - http_post: mbedTLS HTTPS（需 CAGENT_RUNTIME_OPENVELA_TLS）
 *   - mutex_*: pthread_mutex
 *   - enter/exit_critical: pthread_mutex（非 ISR 安全，适用于单核场景）
 */
void agent_runtime_openvela_fill(agent_runtime_t *runtime);

#ifdef __cplusplus
}
#endif
