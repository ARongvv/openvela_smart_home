# BOX-3 LCD 显示测试 demo 方案

> 状态：2026-08-07，方案评审用。
>
> 目的：为 ESP32-S3-BOX-3 提供一个**独立于 smart_home** 的屏幕显示测试 demo，
> 快速验证 LCD/背光/色深/触摸是否正常，排障时不依赖 LLM/网络/MCP。

## 一、背景与动机

smart_home 的 LVGL UI 依赖 LLM/网络/MCP——屏幕出问题时难以判断是"屏幕硬件问题"
还是"应用逻辑/网络阻塞"（之前 goldfish 黑屏排查的教训）。需要一个**最小化的
屏幕测试 demo**：只初始化 LCD + LVGL，画色块，确认屏幕本身正常。

## 二、目标

1. **色块验证**：全屏红→绿→蓝循环，验证 LCD 驱动、背光、颜色、刷新。
2. **触摸验证**（第二步）：LVGL 显示触摸坐标，验证 GT911。
3. **独立可跑**：不依赖 cAGENT/MCP/WiFi，编译快、体积小、排障干净。

## 三、目录结构与新建文件

### demo 应用 `demos/box3_lcd_test/`

| 文件 | 内容 |
|------|------|
| `Kconfig` | `BOX3_LCD_TEST` 开关 + 栈/优先级 |
| `Makefile` | CSRCS/MAINSRC/PROGNAME |
| `Make.defs` | `CONFIGURED_APPS +=` |
| `CMakeLists.txt` | CMake 构建 |
| `src/box3_lcd_test_main.c` | 核心：LVGL 初始化 + 色块循环 |
| `README.md` | 构建/烧录说明 |

### board 配置 `board/esp32s3-box-3/configs/lcd_test/`

| 文件 | 内容 |
|------|------|
| `defconfig` | 最小化：LCD + LVGL + box3_lcd_test |

### 软链接（openvela 工作区）

```bash
ln -sfnT demos/box3_lcd_test packages/demos/box3_lcd_test
mkdir -p vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/lcd_test
ln -sfn <defconfig路径> .../configs/lcd_test/defconfig
```

## 四、核心实现设计（box3_lcd_test_main.c）

### 4.1 初始化（复用 smart_home_lvgl 的 LVGL 初始化模式）

```c
#include <nuttx/lcd/lcd_dev.h>   /* 或 LVGL nuttx 适配 */
#include <lvgl/lvgl.h>

int main(int argc, char *argv[])
{
    lv_nuttx_dsc_t info;
    lv_nuttx_result_t result;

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
        return EXIT_FAILURE;
    }
    printf("[box3_lcd_test] disp=%p indev=%p\n",
           (void *)result.disp, (void *)result.indev);
    ...
}
```

关键：复用 smart_home 的 LVGL 初始化路径（`lv_nuttx_dsc_init` +
`lv_nuttx_init`），但不 include 任何 agent/cAGENT 头。

### 4.2 色块循环

```c
static const lv_color_t g_colors[] = {
    lv_color_hex(0xFF0000),  /* 红 */
    lv_color_hex(0x00FF00),  /* 绿 */
    lv_color_hex(0x0000FF),  /* 蓝 */
    lv_color_hex(0xFFFFFF),  /* 白 */
    lv_color_hex(0x000000),  /* 黑 */
};

for (;;) {
    for (i = 0; i < 5; i++) {
        lv_obj_set_style_bg_color(lv_scr_act(), g_colors[i], 0);
        lv_refr_now(NULL);          /* 强制刷新 */
        sleep(2);                   /* 每色 2 秒 */
    }
}
```

- 5 色循环：红/绿/蓝验证色深，白/黑验证背光与对比。
- `lv_refr_now(NULL)` 强制刷新，不依赖触摸/事件。

### 4.3 触摸回显（第二步，Kconfig 可选）

```c
#ifdef CONFIG_BOX3_LCD_TEST_TOUCH
/* LVGL 显示当前触摸坐标 */
static void touch_label_update(lv_timer_t *t)
{
    lv_indev_t *indev = lv_indev_get_next(NULL);
    lv_point_t point;
    if (indev && lv_indev_get_point(indev, &point) == LV_RES_OK) {
        lv_label_set_text_fmt(g_touch_label, "touch: %d,%d", point.x, point.y);
    }
}
#endif
```

## 五、defconfig 设计（最小化）

基于 smart_home defconfig 裁剪：**去掉 cAGENT/MCP/WiFi/Node**，保留 LCD/LVGL：

```text
# 保留
CONFIG_ESP32S3_BOX_LCD=y
CONFIG_LCD_ILI9341=y
CONFIG_LCD_ILI9341_IFACE0=y
CONFIG_LCD_RPORTRAIT=y
CONFIG_ESP32S3_BOARD_TOUCHSCREEN=y
CONFIG_BOARD_LATE_INITIALIZE=y
CONFIG_BOARDCTL=y
CONFIG_GRAPHICS_LVGL=y
CONFIG_LV_USE_NUTTX_LCD=y
CONFIG_LV_USE_NUTTX_TOUCHSCREEN=y
CONFIG_LV_NUTTX_LCD_DOUBLE_BUFFER=y
CONFIG_LV_USE_LODEPNG=y        # 可选
CONFIG_LV_COLOR_16_SWAP=y      # BOX-3 LCD 字节序

# 去掉（smart_home 有，lcd_test 不需要）
# CONFIG_SMART_HOME_DEMO is not set
# CONFIG_CAGENT is not set      # 若 lcd_test 不依赖
# CONFIG_SMART_HOME_NODE_GATEWAY is not set
# CONFIG_SMART_HOME_MCP_BRIDGE is not set

# 新增
CONFIG_BOX3_LCD_TEST=y
```

## 六、验收标准

| 检查项 | 预期 |
|--------|------|
| 编译 | `./build.sh .../lcd_test/` 成功 |
| 屏幕 | 红→绿→蓝→白→黑循环（每色 2 秒） |
| 背光 | 黑屏时背光熄灭？白屏时最亮？（验证 PWM 背光） |
| 触摸（可选） | 触摸屏上显示坐标（若启用 `BOX3_LCD_TEST_TOUCH`） |
| 排障价值 | 若色块正常 → 屏幕 OK，问题在应用层；若异常 → 屏幕/驱动问题 |

## 七、分期

| 阶段 | 内容 |
|------|------|
| P1 | 色块循环（红/绿/蓝/白/黑）+ 独立 defconfig + 编译烧录验证 |
| P2 | 触摸回显（Kconfig 可选）+ 灰度渐变（验证色深） |
| P3 | （可选）与 smart_home 对比：屏幕正常则问题在应用层 |

## 八、风险与注意

1. **复用 LVGL 初始化**：`lv_nuttx_dsc_init` / `lv_nuttx_init` 的用法与 smart_home
   完全一致，避免踩"初始化顺序"坑。
2. **字节序**：`LV_COLOR_16_SWAP` 必须与 BOX-3 LCD 匹配（smart_home defconfig 已有）。
3. **触摸独立**：色块测试不依赖触摸，若色块正常但触摸异常 → 触摸驱动问题，
   与屏幕无关。
4. **不依赖 cAGENT**：`BOX3_LCD_TEST` 不 select CAGENT，避免编译链复杂。
