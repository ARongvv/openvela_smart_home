/* SPDX-License-Identifier: Apache-2.0 */
/*
 * BOX-3 LCD 显示测试 demo。
 *
 * 独立于 smart_home/cAGENT/网络的最小屏幕测试：
 *   - LVGL 初始化（复用 smart_home 的 lv_nuttx 模式）
 *   - 红/绿/蓝/白/黑 5 色全屏循环（每色 2 秒，强制刷新）
 *   - 可选：触摸坐标回显（CONFIG_BOX3_LCD_TEST_TOUCH）
 *
 * 见 docs/design/box3-lcd-test-plan.md。
 */

#include <nuttx/config.h>

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <lvgl/lvgl.h>
#include "lv_nuttx_entry.h"

#ifdef CONFIG_BOX3_LCD_TEST_TOUCH
static lv_obj_t *g_touch_label;

/* 触摸坐标回显：每秒刷新标签显示当前触摸点 */
static void touch_label_update(lv_timer_t *timer)
{
    lv_indev_t *indev = lv_indev_get_next(NULL);
    lv_point_t point;

    (void)timer;

    if (!indev) {
        return;
    }
    lv_indev_get_point(indev, &point);
    lv_label_set_text_fmt(g_touch_label, "touch: %d, %d", point.x, point.y);
}
#endif

int main(int argc, char *argv[])
{
    static const uint32_t colors[] = {
        0xFF0000, /* 红 */
        0x00FF00, /* 绿 */
        0x0000FF, /* 蓝 */
        0xFFFFFF, /* 白 */
        0x000000, /* 黑 */
    };
    static const char *names[] = { "RED", "GREEN", "BLUE", "WHITE", "BLACK" };
    lv_nuttx_dsc_t info;
    lv_nuttx_result_t result;
    lv_obj_t *scr;
    size_t i;

    (void)argc;
    (void)argv;

    printf("[box3_lcd_test] starting\n");

    lv_init();

    lv_nuttx_dsc_init(&info);
#ifdef CONFIG_LV_USE_NUTTX_LCD
    info.fb_path = "/dev/lcd0";
#endif
#ifdef CONFIG_INPUT_TOUCHSCREEN
    info.input_path = "/dev/input0";
#endif

    lv_nuttx_init(&info, &result);
    if (!result.disp) {
        printf("[box3_lcd_test] disp init FAILED\n");
        lv_deinit();
        return EXIT_FAILURE;
    }
    printf("[box3_lcd_test] disp=%p indev=%p\n",
           (void *)result.disp, (void *)result.indev);

    scr = lv_scr_act();

#ifdef CONFIG_BOX3_LCD_TEST_TOUCH
    g_touch_label = lv_label_create(scr);
    lv_obj_set_style_text_color(g_touch_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(g_touch_label, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g_touch_label, LV_OPA_COVER, 0);
    lv_label_set_text(g_touch_label, "touch: -");
    lv_obj_align(g_touch_label, LV_ALIGN_TOP_LEFT, 8, 8);
    lv_timer_create(touch_label_update, 1000, NULL);
#endif

    /* 色块循环：每色 2 秒，lv_refr_now 强制刷新 */
    printf("[box3_lcd_test] color loop start\n");
    for (i = 0;; i = (i + 1) % (sizeof(colors) / sizeof(colors[0]))) {
        printf("[box3_lcd_test] color: %s (0x%06X)\n", names[i], colors[i]);
        lv_obj_set_style_bg_color(scr, lv_color_hex(colors[i]), 0);
        lv_refr_now(NULL);
        sleep(2);
    }

    /* 不会到达 */
    lv_deinit();
    return EXIT_SUCCESS;
}
