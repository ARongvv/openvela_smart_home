/* SPDX-License-Identifier: Apache-2.0 */
/**
 * cagent_addons: gateway 角色（粘合层，依赖 cAGENT）。
 *
 * listen + 每连接接收线程；connect 鉴权与节点表管理；
 * 节点上线/掉线时经 glue 注册/注销远程工具；
 * invoke 经 pending 表（cond 超时等待）关联结果，掉线立即唤醒；
 * 发送路径写锁防帧交错。
 *
 * 骨架状态：实现待补（P2）。见 docs/cagent-addons-design.md §5.4。
 */
