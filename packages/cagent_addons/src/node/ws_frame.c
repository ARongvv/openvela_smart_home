/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: WebSocket 帧收发（协议层）。
 *
 * client 方向按 RFC 6455 加 mask，server 方向不加 mask；
 * 支持 text/close/ping/pong，单帧上限 CAGENT_ADDONS_RECV_BUF_SIZE。
 *
 * 骨架状态：实现待补（P1）。见 docs/cagent-addons-design.md §5.1。
 */
