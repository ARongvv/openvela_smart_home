/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Log a diagnostic pointer without relying on board-private memory headers. */
void ov_mem_region_log(const char *label, const void *pointer);

#ifdef __cplusplus
}
#endif
