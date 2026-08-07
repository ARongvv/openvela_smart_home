/* SPDX-License-Identifier: Apache-2.0 */
/*
 * BOX-3 LCD 显示测试 demo 主程序（骨架）。
 *
 * 实现待补（见 docs/design/box3-lcd-test-plan.md）：
 *   - LVGL 初始化（复用 smart_home_lvgl 的 lv_nuttx_dsc_init/lv_nuttx_init 模式）
 *   - 红/绿/蓝/白/黑 5 色循环（每色 2 秒，lv_refr_now 强制刷新）
 *   - 可选：触摸坐标回显（CONFIG_BOX3_LCD_TEST_TOUCH）
 */
