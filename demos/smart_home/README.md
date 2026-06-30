# smart_home

智能家居 cAGENT demo 骨架。将 agent 组装、本地工具、领域 Skill、虚拟设备状态和终端 UI 分离，开发者后续可将虚拟设备层替换为真实智能家居驱动。

本 demo 旨在展示产品级嵌入式 Agent 的工程结构，而非仅演示如何调用一次模型。

## 架构

```text
                 +----------------------+
 用户 / NSH ---> | ui/ 终端前端          |
                 +----------+-----------+
                            |
                            v
                 +----------------------+
                 | agent/ cAGENT 装配    |
                 | model + tools+skills |
                 +----------+-----------+
                            |
              +-------------+-------------+
              |                           |
              v                           v
  +-----------------------+    +------------------------+
  | skills/ 领域策略       |    | tools/ LLM 可执行动作   |
  | 注入给 LLM 的上下文    |    | set_light/run_scene... |
  +-----------------------+    +-----------+------------+
                                           |
                                           v
                                +-----------------------+
                                | device/ 虚拟家居状态   |
                                | 后续替换为真实驱动      |
                                +-----------------------+
```

运行时流程：

```text
用户输入
  -> cAGENT 构建 context（system prompt + skills + device state）
  -> 模型返回普通回答或 tool_calls
  -> 工具对虚拟设备状态执行操作
  -> 工具结果写回 session
  -> 模型生成最终 assistant 回答
  -> UI 打印回答和事件时间线
```

## 模块

```text
src/
  app/
    smart_home_main.c      进程入口

  agent/
    smart_home_agent.c     创建 cAGENT，绑定模型，注册 tools/skills
    smart_home_agent.h     应用层 Agent 对象和运行 API

  tools/
    smart_home_tools.c     LLM 可调用的动作
    smart_home_tools.h

  skills/
    smart_home_skills.c    注入模型上下文的领域策略
    smart_home_skills.h

  device/
    smart_home_device.c    虚拟家居状态和场景执行
    smart_home_device.h

  ui/
    smart_home_ui.c        终端交互循环和 cAGENT 事件时间线
    smart_home_ui.h
    lvgl/
      smart_home_lvgl.c            LVGL runtime 入口和 run loop
      smart_home_lvgl_agent.c      Agent worker 与 lv_async_call 回写
      smart_home_lvgl_chat.c       对话气泡和工具调用卡片
      smart_home_lvgl_nav.c        底部导航
      smart_home_lvgl_panel.c      设备面板和控制弹窗
      smart_home_lvgl_settings.c   设置页
      smart_home_lvgl_style.c      颜色、卡片样式、可选字体资源

  config/
    smart_home_config.h    host/model/key、session id 和 buffer 大小
```

## 分层边界

`agent/` 负责 cAGENT 集成：

- `agent_create_simple()`
- `agent_attach_openai()`
- `agent_register_tool_simple()`
- `agent_register_skill()`
- `agent_register_context_provider()`
- `agent_set_event_callback()`

`tools/` 是 LLM 的动作面。工具应短小、确定性、返回 JSON。不应打印 UI 文本或直接与模型对话。

`skills/` 是策略和领域知识。在 cAGENT 中，Skill 是上下文而非可执行函数。Skill 告诉模型智能家居应该如何行为，工具执行实际的状态变更。

`device/` 是硬件边界。当前实现为内存中的虚拟家居。要接入真实设备，保持工具 schema 不变，将本层函数替换为驱动、总线、RPC、Matter、BLE、Wi-Fi 或厂商 SDK 调用。

`ui/` 负责用户交互和观测。打印对话提示符、assistant 输出和 ReAct 事件时间线，但不持有设备状态。

UI 架构先收敛为两条路径：

- 默认可运行路径：`CONFIG_SMART_HOME_DEMO_UI_CONSOLE=y`，使用 NSH/console。
- 产品 UI 路径：`CONFIG_SMART_HOME_DEMO_UI_LVGL=y`，使用圆屏 LVGL。

LVGL 的三屏职责固定为：

| 屏幕 | 职责 |
|------|------|
| 面板 | 设备管理与控制：设备状态、按房间筛选、创建、编辑、删除 |
| 对话 | Agent 聊天、工具调用链、错误/超时反馈 |
| 设置 | LLM 后端 preset、host/path/port、model、API key、timeout 和输出预算 |

## 工具

当前注册 8 个 LLM 可见工具：

| 工具 | 用途 |
|------|------|
| `get_home_status` | 以 JSON 返回当前虚拟家居状态 |
| `get_weather` | 查询指定位置的 demo 模拟天气 |
| `set_light` | 设置指定房间第一盏灯的状态和亮度 |
| `set_ac` | 设置指定房间第一台空调的状态、模式、风速和温度 |
| `run_scene` | 执行睡眠、电影、离家、回家场景 |
| `set_timer` | 创建 demo 定时器或提醒 |
| `list_timers` | 查询当前 demo 定时器 |
| `cancel_timer` | 按 id 取消 demo 定时器 |

`get_weather` 当前返回结构化的模拟天气数据，便于展示 Agent 如何把室外天气和室内设备控制结合起来。
`set_timer`/`list_timers`/`cancel_timer` 当前使用 demo 内存表记录 timer，不依赖后台 cron service，
也不会在到期时自动触发真实设备动作；后续可在工具内部替换为 openvela timer、cron service 或云端调度。

工具调用链示例：

```text
home> 我要睡觉了

MODEL_REQ
MODEL_RESP
TOOL_CALL run_scene {"scene":"sleep"}
TOOL_RES  run_scene {"bedroom":...}
MODEL_REQ
MODEL_RESP
assistant: 已进入睡眠模式...
```

## Skills

demo 注册两个 Skill：

- `smart_home_scenes`: 场景映射和预期设备变更
- `smart_home_safety`: 亮度/温度上下限和安全准则

模型在决定调用 `run_scene`、`set_light`、`set_ac` 或 `get_home_status` 时可参考这些 Skill。

## 设备模型

虚拟状态当前使用动态设备表，而不是写死三个字段：

```text
devices[]:
  id
  room        living_room | bedroom
  name
  type        light | ac
  on
  brightness
  temperature
  mode
  fan_speed
```

默认启动时创建：

| 房间 | 设备 |
|------|------|
| `living_room` | `Living Light` |
| `bedroom` | `Bedroom Light` |
| `bedroom` | `Bedroom AC` |

Panel 页支持：

- `All/Living/Bedroom` 按房间筛选设备。
- 点击 `Add Device` 新增灯或空调。
- 点击设备卡片进入控制弹窗。
- 控制弹窗可开关设备、调整亮度/温度/空调模式/风速。
- 控制弹窗的 `Edit` 可修改设备名称和房间。
- 控制弹窗的 `Delete` 可删除设备。

当前 LLM-visible tools 仍保持精简 schema：`set_light`/`set_ac` 通过 `room + type`
控制该房间第一个同类设备。Panel 本地控制则按 `device_id` 精确控制单个设备。
这样 demo 可以展示设备目录管理，又不会让 ReAct 工具 schema 过早膨胀。

场景在 `src/device/smart_home_device.c` 中实现。

## 环境准备

smart_home demo 依赖 openvela 操作系统和 cAGENT Agent 框架，推荐在 QEMU
模拟器上开发调试。

### 系统要求

- **宿主机**：Linux (Ubuntu 20.04+ / Debian 11+)，x86_64 或 ARM64
- **编译器**：aarch64-none-elf-gcc (openvela toolchain)
- **模拟器**：QEMU goldfish-arm64 (openvela 内置脚本 `./emulator.sh`)
- **ADB**：Android Debug Bridge (可单独安装或使用 openvela 预编译版本)
- **磁盘空间**：~8 GB (源码 + 构建产物)

### 获取 openvela

```bash
# 克隆 openvela 主仓库
git clone https://github.com/open-vela/openvela.git
cd openvela

# 初始化子模块（包括 cAGENT）
git submodule update --init --recursive
```

cAGENT 位于 `packages/cAGENT/`，作为 openvela 的子模块自动拉取，
无需单独安装。

### 构建配置

首次构建 goldfish-arm64 模拟器：

```bash
# 配置 goldfish-arm64 模拟器
./build.sh vendor/openvela/boards/vela/configs/goldfish-arm64-v8a-ap menuconfig
```

在 menuconfig 中确认或启用以下配置：

| 配置项 | 值 | 说明 |
|--------|-----|------|
| `CONFIG_SMART_HOME_DEMO` | `y` | 启用 smart_home demo |
| `CONFIG_CAGENT` | `y` | 启用 cAGENT 核心库 (由 SMART_HOME_DEMO 自动选中) |
| `CONFIG_CAGENT_MODEL_OPENAI` | `y` | OpenAI-compatible 模型 provider |
| `CONFIG_CAGENT_RUNTIME_OPENVELA` | `y` | openvela/NuttX 平台 runtime |
| `CONFIG_CAGENT_RUNTIME_OPENVELA_TLS` | `y` | mbedTLS HTTPS 支持 |
| `CONFIG_LV_USE_FREETYPE` | `y` | FreeType 字体渲染 (CJK 支持) |
| `CONFIG_LIB_PNG` | `y` | PNG 解码库 |
| `CONFIG_LV_USE_LIBPNG` 或 `CONFIG_LV_USE_LODEPNG` | `y` | LVGL PNG 解码器 |
| `CONFIG_SYSTEM_ADBD` | `y` | ADB 守护进程 (资源推送) |

UI 后端二选一：

| 配置项 | 说明 |
|--------|------|
| `CONFIG_SMART_HOME_DEMO_UI_CONSOLE=y` | 终端 UI (默认，可运行) |
| `CONFIG_SMART_HOME_DEMO_UI_LVGL=y` | LVGL 圆屏 UI (产品方向) |

### 构建

```bash
# 完整构建
./build.sh vendor/openvela/boards/vela/configs/goldfish-arm64-v8a-ap/ -j$(nproc)

# 如需清理后重新构建
./build.sh vendor/openvela/boards/vela/configs/goldfish-arm64-v8a-ap/ distclean -j$(nproc)
```

### API Key 准备

修改 `src/config/smart_home_config.h` 中的默认后端配置：

```c
#define SMART_HOME_DEMO_HOST    "api.deepseek.com"
#define SMART_HOME_DEMO_PATH    "/v1/chat/completions"
#define SMART_HOME_DEMO_PORT    "443"
#define SMART_HOME_DEMO_API_KEY "sk-your-api-key"
#define SMART_HOME_DEMO_MODEL   "deepseek-v4-flash"
```

`API_KEY` 从对应服务商获取（DeepSeek / Kimi / 通义千问 等）。
运行时可在 LVGL 设置页选择 DeepSeek、Kimi、Qwen、OpenAI 或 Custom 后端。
选择 preset 会自动填充 host/path/port/model，但不会覆盖 API key；点击 Apply 后下一次
Agent 调用生效，不需重新编译。

### 资源部署

PNG 图标和 MiSans 字体文件存放在 `res/` 目录下，需推送到设备：

```bash
# 通过 ADB (QEMU 启动后)
adb push apps/packages/demos/smart_home/res/icons/. /data/res/icons/
adb push apps/packages/demos/smart_home/res/fonts/. /data/res/fonts/
```

详见 [运行](#运行) 节的完整启动流程。

## 运行

修改 `src/config/smart_home_config.h` 中的 API key 和 model，编译后在 openvela 上运行：

```sh


# 在 QEMU NSH 中启动 ADB 守护进程
adbd &

# 回到 Linux 终端，连接并推送资源
adb connect localhost:5555
adb shell mkdir -p /data/res/icons /data/res/fonts
adb push apps/packages/demos/smart_home/res/icons/. /data/res/icons/
adb push apps/packages/demos/smart_home/res/fonts/. /data/res/fonts/
adb push apps/packages/demos/smart_home/res/skills/. /data/res/skills/

adb push apps/packages/demos/smart_home/res /data/

# QEMU NSH 中启动 LVGL UI（后台）
ifup eth0
renew eth0
smart_home &

# 从 NSH 命令行发送消息，驱动 Agent 并更新 LVGL 面板和对话气泡
smart_home "我要睡觉了"
smart_home "打开客厅灯，亮度 35%"
```

LVGL Panel 支持模拟家庭环境变化。点击 `Temp`、`Humidity`、`Light` 三个环境卡片，
可以修改虚拟传感器值。环境值会进入 `get_home_status` 和 cAGENT context，Agent
可以基于新的温度、湿度、环境光状态决定是否调用灯光或空调工具。环境值代表传感器
输入，不提供 LLM-visible `set_environment` 工具。

终端 UI 模式使用 NSH 终端输入，支持多轮对话：

```text
home> env
environment: Temp 26C | Hum 45% | Light 300lx
home> env temp 31
environment: Temp 31C | Hum 45% | Light 300lx
home> env light 30
environment: Temp 31C | Hum 45% | Light 30lx
home> 打开客厅灯，亮度 35%
home> 我要看电影
home> 上海今天天气怎么样
home> 10 分钟后提醒我关灯
home> quit
```

`env temp <0-45>`、`env hum <0-100>`、`env light <0-1000>` 是 demo 本地命令，
只修改模拟传感器状态，不经过 LLM 工具调用。

LVGL UI 使用相同的 `smart_home_agent_app_t`。当通过 NSH 命令行执行
`smart_home "..."` 时：

1. `smart_home_main` 完成 Agent 和 LVGL 初始化
2. 用户输入在 `lvgl_run` 入口处通过 `smart_home_lvgl_chat_send_text()` 投递到 worker 线程
3. worker 调用 `agent_run()`，event callback 通过 `lv_async_call()` 将气泡、工具卡片、错误信息推送到 LVGL 对话界面
4. Chat 页也提供 LVGL 输入框和软键盘，可在模拟器里点击输入框后输入并发送

Chat 屏幕底部有输入栏和状态文本，显示当前请求状态（`Asking cAGENT ...` 或 `Done`）。
模拟器中可以使用 LVGL 软键盘与 Agent 对话；宿主机物理键盘是否能直接输入到
LVGL 取决于 openvela 的 input device/uinput 配置。

图标部署：25 张 PNG 源文件存放在 `res/icons/`。推荐将图标直接推送到
`/data/res/icons/`，字体推送到 `/data/res/fonts/`。如果使用
`adb push apps/packages/demos/smart_home/res/ /data/res/`，ADB 会把资源放到
`/data/res/res/icons/`；当前 LVGL UI 会自动 fallback 到这个路径，但推荐部署路径
仍是 `/data/res/icons/`。

LVGL Chat 页按当前 display 的短边作为方形工作区进行布局。用户消息靠右显示，
Agent 回复、工具调用卡片和错误信息靠左显示，更接近常见聊天窗口。

LVGL UI 的默认界面文案使用英文，避免最小 demo 依赖 CJK 字体资源。
如果后续需要中文或其他本地化文案，可以通过 FreeType 加载 MiSans，
默认字体路径为：

```text
CONFIG_SMART_HOME_DEMO_DATA_ROOT /res/fonts/MiSans-Normal.ttf
```

默认 `CONFIG_SMART_HOME_DEMO_DATA_ROOT="/data"`，也就是
`/data/res/fonts/MiSans-Normal.ttf`。如果字体不存在，UI 会回退到 LVGL
内置 Montserrat 字体；当前英文界面仍可正常显示。

PNG 图标从 `CONFIG_SMART_HOME_DEMO_UI_LVGL_ICONS` 加载，默认路径为
`/data/res/icons`。源码资源位于 `res/icons/`，需要随镜像或 data partition
部署到目标路径；LVGL UI 依赖 `LV_USE_LIBPNG` 或 `LV_USE_LODEPNG` 解码 PNG。

Markdown Skill 示例资源位于 `res/skills/`。当前 demo 仍使用 C 代码内置 Skill 注册，
这些 Markdown 文件用于后续文件式 Skill loader，格式为 front matter 加正文：
`name`、`description`、`priority`、`flags` 描述元数据，正文为完整策略。

## Kconfig

smart_home demo 依赖 openvela 平台和 cAGENT 框架。以下为可运行的最小配置：

```text
# ── openvela / 网络 ──
CONFIG_ETC_ROMFS=y
CONFIG_FS_ROMFS=y
CONFIG_SYSTEM_ADBD=y            # ADB 守护进程 (资源推送)

# ── cAGENT ──
CONFIG_CAGENT=y                 # 由 SMART_HOME_DEMO 自动选中
CONFIG_CAGENT_MODEL_OPENAI=y
CONFIG_CAGENT_RUNTIME_OPENVELA=y
CONFIG_CAGENT_RUNTIME_OPENVELA_TLS=y

# ── smart_home demo ──
CONFIG_SMART_HOME_DEMO=y
CONFIG_SMART_HOME_DEMO_DATA_ROOT="/data"
CONFIG_SMART_HOME_DEMO_UI_LVGL_ICONS="/data/res/icons"

# UI 二选一
CONFIG_SMART_HOME_DEMO_UI_CONSOLE=y   # 终端 UI (默认, 可运行)
# CONFIG_SMART_HOME_DEMO_UI_LVGL=y    # LVGL 圆屏 UI

# ── LVGL + 字体 (LVGL 模式) ──
CONFIG_GRAPHICS_LVGL=y
CONFIG_LV_USE_FREETYPE=y        # CJK 字体支持
CONFIG_LIB_FREETYPE=y
CONFIG_LIB_PNG=y                # PNG 图标解码
CONFIG_LV_USE_LIBPNG=y
CONFIG_LV_USE_LODEPNG=y
```

`CONFIG_SMART_HOME_DEMO` 自动通过 `select` 拉取 cAGENT 核心库和模型 provider。
`CONFIG_SMART_HOME_DEMO_DATA_ROOT` 指定资源文件查找根目录（字体、图标的父目录）。
终端 UI (`CONSOLE`) 可在 NSH 中直接运行，LVGL UI 需要额外的图形依赖。

构建前在 menuconfig 中确认以上配置项均已启用。详见 [环境准备](#环境准备) 节。

## 范围

第一版为仅含虚拟设备的骨架：

- 灯光：客厅、卧室
- 空调：卧室
- 场景：睡眠、电影、离家、回家
- 工具：`get_home_status`、`set_light`、`set_ac`、`run_scene`

暂不包括：

- 真实设备驱动
- 持久化家居状态
- 账号/用户权限模型
- 多房间发现

LVGL 图形化 UI 目前已经按页面拆分为面板、对话、设置和公共样式/Agent 桥接模块。后续新增设备、工具调用详情或模型配置表单，应优先扩展对应页面模块，避免重新堆回单个大文件。

以上应在不改动 `agent/` 中 cAGENT 集成形态的前提下，通过扩展 `device/`、`ui/` 和已注册的 Skill 来添加。
