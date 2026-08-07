# SmartHome AI Agent — 基于 openvela 智能体的智能家居控制系统

<p align="center">
  <img src="logs/演示.gif" alt="SmartHome AI Agent 演示" width="720">
</p>

## 一、作品简介

SmartHome AI Agent 是一款运行在 openvela（NuttX RTOS 实时操作系统）上的 **AI 驱动智能家居控制器**。用户通过自然语言对话即可控制灯光、空调等家居设备，系统基于 cAGENT 框架实现 ReAct 推理循环，LLM 自主决定何时调用工具、查询设备状态，实现真正的智能决策。

**核心亮点：**

- **9 个 LLM 工具**：灯光控制、空调控制、设备状态查询、天气查询、场景执行、定时器管理、Skill 读取
- **5 个领域技能**：设备控制策略、安全规则、场景定义、定时器策略、天气感知
- **双模 UI**：Console 命令行 + LVGL 图形界面（设备面板 / AI 对话 / 设置三页面）
- **多模型热切换**：运行时切换 DeepSeek、Kimi、通义千问、OpenAI 后端，无需重编译
- **跨平台**：QEMU 模拟器 + ESP32-S3-BOX-3 真机，一次开发多端部署
- **ESP32-S3-BOX-3 适配**：提供 ESP32-S3-BOX-3（与 ESP32-S3-BOX 不同）板级配置、触摸屏/LCD/LittleFS 资源部署和真机运行流程

**初赛要求：**

| 初赛要求 | 本项目对应实现 | 位置 |
|----------|----------------|------|
| 至少 2 个智能家居自定义工具 | 已注册 9 个 LLM 工具，覆盖灯光、空调、状态查询、天气、场景、定时器和 Skill 读取 | `demos/smart_home/src/tools/` |
| 自然语言控制闭环 | cAGENT ReAct 循环完成“用户意图 → 工具调用 → 工具结果 → 自然语言反馈” | `demos/smart_home/src/agent/` |
| 系统可运行、功能完整 | 支持 QEMU goldfish-arm64 和 ESP32-S3-BOX-3 真机运行，提供 Console/LVGL 双交互入口 | `board/`、`demos/smart_home/src/ui/` |
| 可复现运行说明 | README 提供环境准备、软链接、LLM/API Key、QEMU 和 BOX-3 构建运行步骤 | `README.md`、`demos/smart_home/docs/` |
| 基本异常处理 | 覆盖网络、API 超时、工具失败、设备未找到、API Key 无效和内存不足等场景 | “5.4 异常处理” |
| 开源合规 | 提供 LICENSE、NOTICE 和 THIRD-PARTY-NOTICES，说明自研代码与第三方软件/资源许可 | `LICENSE`、`NOTICE`、`THIRD-PARTY-NOTICES` |
| 运行演示 | 提供演示 GIF、演示视频和 AI Coding 日志目录 | `logs/` |

**已覆盖的复赛拓展项：**

| 复赛拓展项 | 完成情况 | 本项目对应实现 | 位置 |
|------------|----------|----------------|------|
| A. 技能文件编写 | 已完成 | 提供 5 个 Markdown Skill，覆盖设备控制、安全规则、场景定义、定时器策略和天气感知；应用可通过 `read_skill` 按需读取完整策略 | `demos/smart_home/res/skills/` |
| D. 多 LLM 后端适配 | 已完成 | 支持 DeepSeek、Kimi、通义千问、OpenAI 和自定义 OpenAI-compatible 后端，可在 LVGL Settings 页面运行时切换 | `demos/smart_home/src/config/` |
| F. UI 展示与交互 | 已完成 | 提供 LVGL 图形界面，包含设备面板、AI 对话、模型设置页面，并展示工具调用状态和设备状态 | `demos/smart_home/src/ui/lvgl/` |
| G. 开发板适配 | 已完成 | 适配 ESP32-S3-BOX-3 真机，提供板级配置、LCD、GT911 触摸、Wi-Fi 和 LittleFS data 镜像部署流程 | `board/esp32s3-box-3/` |
| E. 安全增强 | 部分覆盖 | 通过 Skill 和工具参数边界约束亮度、温度、设备操作路径；尚未扩展为通用命令黑白名单或文件权限测试集 | `demos/smart_home/res/skills/smart_home_safety.md` |

### 关于 cAGENT

cAGENT 是本项目内自研的轻量级 C Agent core，用于在 openvela/NuttX 等资源受限环境中实现 ReAct 推理循环。它的设计参考了 openvela `packages/ai_agent` 的端侧 Agent 架构、工具调用流程和部分 openvela 运行时经验，其中 openvela HTTPS runtime 的实现也参考了 `ai_agent/src/infra/vela_tls.c` 的 mbedTLS/NuttX 适配思路。

开发 cAGENT 的初衷不是重新实现一个完整的 openvela AI Agent 产品，而是为 smart_home 提供一个更小、更聚焦、更容易裁剪和讲清楚的 Agent 核心：应用层只关心智能家居设备、场景、Skill 和 UI，模型协议、工具编排、上下文拼装、会话预算、HTTP/TLS runtime 等通用能力由 cAGENT 统一承接。

与 openvela `packages/ai_agent` 相比，cAGENT 的边界更窄，也更适合本项目的比赛交付和嵌入式演示：

| 对比项 | openvela `packages/ai_agent` | 本项目 `packages/cAGENT` |
|--------|------------------------------|--------------------------|
| 定位 | 完整 AI Agent 框架和应用能力包 | 面向嵌入式 demo 的轻量 Agent core |
| 覆盖范围 | 多 LLM、多通道、35+ 内置工具、MCP、语音、视觉、多节点协作 | ReAct loop、工具注册、上下文、session、Skill、模型 provider、runtime 抽象 |
| 接入方式 | CLI、飞书、微信、WebSocket、MQTT、Voice、Node、MCP Client 等通道内置 | 不绑定具体入口，Console/LVGL/业务工具由 smart_home 应用层接入 |
| 工具体系 | 提供搜索、文件、Shell、相机、传感器、飞书、音乐、MCP 等通用工具 | 只提供工具注册和 JSON Schema 生成，9 个智能家居工具由 smart_home 注册 |
| 资源策略 | 通过 Kconfig 关闭可选模块，适配更多通用设备形态 | 通过 Tiny/Default/ReAct profile 控制工具数、Skill 数、buffer 和单次运行限制 |
| 项目关系 | openvela 中的通用 AI Agent 参考实现 | openvela_smarthome 实际使用的自研 Agent core，不作为第三方依赖列入 |

cAGENT 当前已经实现的核心功能包括：

- `agent_run_simple()` 和 ReAct 多步工具调用循环
- OpenAI-compatible 模型 provider，以及 DeepSeek、Kimi、通义千问、OpenAI、自定义后端的接入基础
- LLM tool 注册、参数描述和 JSON Schema 生成
- session 管理、历史消息拼装和轮次级预算控制
- context provider 和 Markdown Skill 注册，用于把设备状态、领域规则和安全策略注入 prompt
- event callback，用于把 Agent 思考、工具调用、模型响应等过程反馈给 Console/LVGL UI
- openvela/NuttX runtime 适配，包括日志、时间、锁、内存分配和可选 mbedTLS HTTPS 请求


这样的拆分让 smart_home 可以把 Agent 能力作为独立基础设施复用：后续如果替换为其他嵌入式业务场景，只需要更换工具、Skill、context provider 和 UI，不需要重写模型调用和 ReAct 编排逻辑。

### - **目前demo并没有实现对设备信息、模型配置等的持续化存储，希望在后续的比赛中进行优化。**
### - **演示参考 logs/演示.gif 和 logs/演示视频.webm。**
---

## 二、快速开始

### 2.1 环境准备

本仓库作为独立提交仓库使用，建议放在 openvela 工作区根目录下：

```bash
cd openvela
git clone https://gitlink.org.cn/arongw/openvela_smarthome.git openvela_smarthome
source build/envsetup.sh
```

其中 `openvela` 表示本机 openvela 源码根目录，例如 `~/openvela`。
请保持克隆后的目录名为 `openvela_smarthome`，后续软链接命令会按这个目录名引用
应用、cAGENT 和板级配置文件。

拉取后将本仓库软链接到 openvela 标准构建位置：

```bash
cd openvela

# 应用和 cAGENT
mkdir -p packages/demos
ln -sfnT ../../openvela_smarthome/demos/smart_home packages/demos/smart_home
ln -sfnT ../openvela_smarthome/packages/cAGENT packages/cAGENT

# Goldfish 模拟器 defconfig
mkdir -p vendor/openvela/boards/vela/configs/goldfish-smart_home
ln -sfn "$(pwd)/openvela_smarthome/board/goldfish-arm64/configs/smart_home/defconfig" \
  vendor/openvela/boards/vela/configs/goldfish-smart_home/defconfig

# ESP32-S3-BOX-3 defconfig
mkdir -p vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home
ln -sfn "$(pwd)/openvela_smarthome/board/esp32s3-box-3/configs/smart_home/defconfig" \
  vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home/defconfig
```

如果目标路径已经是普通目录或普通文件，请先确认里面没有本地改动，再手动备份或移走；上面的 `ln -sfnT` 适合目标不存在或已经是软链接的情况。

openvela 工作区中 `apps/packages` 通常是指向 `../packages` 的软链接，因此
`apps/packages/demos/smart_home` 和 `packages/demos/smart_home` 最终等价。本文档统一使用
`packages/demos/smart_home`，更贴近 Kconfig 实际 source 的路径。

软链接验证：

```bash
readlink -f packages/demos/smart_home
readlink -f packages/cAGENT
readlink -f vendor/openvela/boards/vela/configs/goldfish-smart_home/defconfig
readlink -f vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home/defconfig
```

本仓库包含：

- `demos/smart_home/`：smart_home demo 应用、资源和详细构建文档
- `packages/cAGENT/`：C 语言 Agent 框架
- `board/`：Goldfish 和 ESP32-S3-BOX-3 的参考板级配置
- `scripts/`：数据分区镜像、字体子集和 ESP32-S3 兼容性辅助脚本

构建命令需要在 openvela 工作区根目录执行。完成上述软链接后，可直接按下方命令构建；更完整的双平台说明见 `demos/smart_home/docs/dual-platform-guide.md`。

#### 编译前：关闭无关模块

Goldfish 模拟器的 defconfig 默认开启了 `CONFIG_FEATURE_FRAMEWORK` 和 `CONFIG_QUICKAPP`，
这两个模块依赖 quickapp 头文件和 `CONFIG_HAP_APP_PATH` 宏，而 smart_home 不使用它们，会导致编译报错：

```
fetch_impl.cpp:33:10: fatal error: quickapp_inspector.h: No such file or directory
audio_impl.c:816:17: error: 'CONFIG_HAP_APP_PATH' undeclared
```

仓库中的 defconfig 已将其改为注释状态。如果你基于这个 defconfig 重新 `savedefconfig`，
请注意不要重新启用这两个选项。手动修改方式如下：

```bash
# 打开 board/goldfish-arm64/configs/smart_home/defconfig，将：
#   CONFIG_FEATURE_FRAMEWORK=y
#   CONFIG_QUICKAPP=y
# 改为：
#   # CONFIG_FEATURE_FRAMEWORK is not set
#   # CONFIG_QUICKAPP is not set
```

### 2.2 运行前配置

#### API Key 配置

修改 `demos/smart_home/src/config/smart_home_config.h`：

```c
#define SMART_HOME_DEMO_API_KEY  "sk-your-api-key-here"
```

或在 LVGL UI 的 Settings 页面运行时修改，支持 DeepSeek/Kimi/通义千问/OpenAI/自定义（注意目前仅测试了DeepSeek v4 flash）。首次联网调用模型前必须完成 API key 配置，不要把真实 key 提交到 Git。

#### WiFi 配置

Goldfish 模拟器使用 Ethernet `eth0`，不需要 WiFi 配置。ESP32-S3-BOX-3 真机需要在运行前完成 WiFi 配置：

```bash
echo '{"ssid":"你的WiFi名称","password":"你的WiFi密码"}' > /data/wapi.conf
```

或修改 Kconfig 默认值后重新构建：

```text
CONFIG_SMART_HOME_WIFI_SSID="你的WiFi名称"
CONFIG_SMART_HOME_WIFI_PASSWORD="你的WiFi密码"
```

### 2.3 QEMU 模拟器运行（推荐先用此方式验证）

```bash
# 编译 goldfish-arm64 版本（Console UI）
cd openvela
source build/envsetup.sh
./build.sh vendor/openvela/boards/vela/configs/goldfish-smart_home/ -j8

# in-tree build 产物需要整理到 emulator.sh 期望的目录
mkdir -p cmake_out/vela_goldfish-arm64-v8a-ap
cp nuttx/.config cmake_out/vela_goldfish-arm64-v8a-ap/
cp nuttx/vela_*.bin cmake_out/vela_goldfish-arm64-v8a-ap/
ln -sf ../../nuttx/nuttx cmake_out/vela_goldfish-arm64-v8a-ap/nuttx

# 启动模拟器并部署资源
./emulator.sh cmake_out/vela_goldfish-arm64-v8a-ap
# 或者指定宽高启动
./emulator.sh cmake_out/vela_goldfish-arm64-v8a-ap \
  -skin 800x480

adb push packages/demos/smart_home/res /data/

# 在 NSH 中运行
nsh> ifup eth0
nsh> renew eth0
nsh> smart_home "打开客厅灯"        # 单次命令模式
nsh> smart_home                     # LVGL UI 或 Console 交互模式
```

### 2.4 ESP32-S3-BOX-3 真机部署

#### 编译和烧录
```bash
# 编译 BOX-3 版本（LVGL UI）
cd openvela
source build/envsetup.sh
rm -f nuttx/.config
./build.sh vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home/ -j8

# 烧录固件
cd nuttx
make flash ESPTOOL_PORT=/dev/ttyACM0 ESPTOOL_BAUD=921600
cd ..

# 制作并烧录数据分区（默认含子集字体、图标、技能和 MCP endpoint 配置）
bash openvela_smarthome/scripts/make_box3_littlefs_data_image.sh

# 真机 MCP/Node 联调时显式加入 secrets.json
WITH_SECRETS=1 bash openvela_smarthome/scripts/make_box3_littlefs_data_image.sh
esptool --chip esp32s3 --port /dev/ttyACM0 --baud 921600 \
  write-flash 0xe00000 out/box3_littlefs_data/data_lfs.bin
```
#### 监视设备
```bash
# 监视命令
picocom -b 115200 /dev/ttyACM0
```

```
# 在 NSH 中连接网络
nsh> ifup wlan0
nsh> wapi psk wlan0 88888888 3
nsh> wapi essid wlan0 123 1
nsh> renew wlan0
```
---

## 三、项目结构

```
openvela_smarthome/
├── README.md                    # 本文档
├── LICENSE                      # Apache License 2.0
├── NOTICE                       # 版权声明
├── THIRD-PARTY-NOTICES          # 第三方软件与资源许可声明
├── .gitignore
│
├── demos/
│   └── smart_home/              # ★ 主应用：智能家居 AI Agent
│       ├── README.md            # demo 级说明、文档索引、构建运行流程
│       ├── src/
│       │   ├── app/             # 程序入口 (smart_home_main.c)
│       │   ├── agent/           # AI Agent 封装 (cAGENT 集成)
│       │   ├── config/          # 模型配置 & 多后端预设
│       │   ├── device/          # 虚拟设备层 (灯光/空调/场景/环境)
│       │   ├── tools/           # 9 个 LLM 工具实现
│       │   ├── skills/          # 技能加载器 + 5 个技能文件
│       │   ├── net/             # WiFi/网络状态管理
│       │   ├── voice/           # 语音接口 (预留桩)
│       │   └── ui/
│       │       ├── smart_home_ui.c  # Console UI (REPL)
│       │       └── lvgl/            # LVGL 图形 UI
│       ├── res/
│       │   ├── fonts/           # 可选字体资源
│       │   ├── icons/           # 图标资源
│       │   └── skills/          # 5 个技能 Markdown
│       ├── docs/                # 双平台、BOX-3、UI、环境模拟、多模型等专题文档
│       ├── Kconfig              # NuttX 配置入口
│       ├── Makefile             # NuttX apps 构建规则
│       ├── Make.defs            # NuttX apps 构建片段
│       └── CMakeLists.txt       # CMake 构建规则
│
├── packages/
│   └── cAGENT/                  # 自研 AI Agent 框架
│       ├── README.md
│       ├── include/             # 公共 API 头文件 (agent.h, cagent/*.h)
│       ├── src/
│       │   ├── core/            # Agent 核心：ReAct 循环、上下文构建
│       │   ├── llm/             # LLM 适配：OpenAI 兼容协议、Mock 模型
│       │   ├── memory/          # 会话与记忆管理
│       │   ├── skills/          # 技能注册与注入
│       │   ├── tools/           # 工具注册、JSON Schema、安全守卫
│       │   └── runtime/         # 平台抽象 (NuttX/ESP-IDF/STM32)
│       ├── docs/                # 架构、API、context budget、skill 设计等说明
│       ├── Kconfig
│       ├── Makefile / Make.defs
│       └── CMakeLists.txt
│
├── board/
│   ├── esp32s3-box-3/           # ESP32-S3-BOX-3 BSP
│   │   ├── README.md
│   │   ├── Kconfig
│   │   ├── configs/smart_home/defconfig
│   │   ├── include/             # board.h, board_memorymap.h
│   │   ├── src/                 # LCD ILI9342C、触摸 GT911、SPI、音频
│   │   └── scripts/
│   └── goldfish-arm64/          # QEMU 模拟器配置
│       └── configs/smart_home/defconfig
│
├── scripts/                     # 构建辅助脚本
│   ├── fix_box3_mbedtls_*.sh    # ESP32 mbedTLS 兼容性修复
│   ├── make_box3_littlefs_data_image.sh  # LittleFS 数据镜像
│   ├── subset_font.sh           # 字体子集化
│   └── readme.md                # 脚本使用说明
│
├── docs/
│   ├── contest_problem.md       # 赛题说明
│   └── deliverable_preliminary.md  # 初赛交付物详细文档
│
└── logs/                        # 开发日志与演示材料
    ├── README.md                # AI Coding 日志导出/提交说明
    ├── 演示.gif                 # 演示动图
    └── 演示视频.webm            # 演示视频
    # 真实开发日志按 logs/<github_login>/... 放置
```

---

## 四、系统架构

```
┌──────────────────────────────────────────────────────┐
│                    用户交互层                         │
│  ┌─────────────┐  ┌─────────────────────────────────┐│
│  │ Console UI  │  │         LVGL UI                 ││
│  │  (REPL)     │  │  Panel │ Chat │ Settings        ││
│  └──────┬──────┘  └────────┴────┬───────────────────┘│
│         │                       │  (pthread + async) │
├─────────┴───────────────────────┴────────────────────┤
│                   AI Agent 层 (cAGENT)               │
│  ┌──────────┐ ┌──────────┐ ┌────────────────────┐   │
│  │ ReAct    │ │ Context  │ │ Event Callback     │   │
│  │ Agent    │ │ Builder  │ │ System             │   │
│  │ Loop     │ │          │ │                    │   │
│  └──────────┘ └──────────┘ └────────────────────┘   │
├──────────────────────────────────────────────────────┤
│                  能力注册层                           │
│  ┌────────────┐ ┌─────────────┐ ┌─────────────────┐ │
│  │ 9 Tools    │ │ 5 Skills    │ │ Context Provider│ │
│  │ 设备控制   │ │ 领域知识    │ │ 设备状态注入    │ │
│  │ 天气查询   │ │ 安全策略    │ │ 环境传感器      │ │
│  │ 场景执行   │ │ 场景定义    │ │                 │ │
│  │ 定时器管理 │ │ 定时策略    │ │                 │ │
│  └────────────┘ └─────────────┘ └─────────────────┘ │
├──────────────────────────────────────────────────────┤
│                   设备抽象层                         │
│  Virtual Device Table (8 devices max)                │
│  • 灯光: on/off + 亮度(0-100%)                       │
│  • 空调: on/off + 模式 + 风速 + 温度(16-30°C)       │
│  • 场景: sleep/movie/away/home                       │
│  • 环境: 温度/湿度/光照 模拟传感器                   │
├──────────────────────────────────────────────────────┤
│                   基础设施层                         │
│  WiFi(WPA2) │ TLS/HTTPS │ JSON解析 │ NuttX RTOS    │
└──────────────────────────────────────────────────────┘
```

---

## 五、功能说明

### 5.1 自定义工具（9 个，满足评分要求：至少 2 个）

| 工具名 | 功能 | 参数 | 读写属性 |
|--------|------|------|----------|
| `get_home_status` | 查询全部设备和环境状态 | 无 | 只读 |
| `get_weather` | 查询模拟天气数据 | `location` | 只读 |
| `set_light` | 控制灯光开关和亮度 | `room`, `on`, `brightness` | 读写 |
| `set_ac` | 控制空调模式/风速/温度 | `room`, `on`, `mode`, `temperature`, `fan_speed` | 读写 |
| `run_scene` | 执行预设场景 | `scene` (sleep/movie/away/home) | 读写 |
| `set_timer` | 创建定时器/提醒 | `delay_seconds`, `message`, `name` | 读写 |
| `list_timers` | 列出活跃定时器 | 无 | 只读 |
| `cancel_timer` | 取消定时器 | `id` | 读写 |
| `read_skill` | 读取领域 Skill 完整策略 | `name` | 只读 |

### 5.2 自然语言控制闭环（满足评分要求：意图→工具→反馈）

完整链路示例：

```
用户输入: "我要睡觉了"
    ↓ 意图理解
Agent 推理: 用户想进入睡眠场景
    ↓ 工具调用
调用 run_scene(scene="sleep")
    → 客厅灯关闭、卧室灯亮度10%、卧室空调26°C制冷
    ↓ 结果反馈
Agent 回复: "已为您开启睡眠模式：客厅灯已关闭，卧室灯调至10%，空调设为26°C制冷。"
```

更多示例：
- "打开客厅灯" → `set_light(room="living_room", on=true, brightness=60)`
- "现在室温多少度" → `get_home_status()` → 返回环境温度
- "上海今天天气怎么样" → `get_weather(location="Shanghai")`
- "5分钟后提醒我喝水" → `set_timer(delay_seconds=300, message="喝水")`

### 5.3 领域技能（5 个 Markdown 文件）

| 技能文件 | 功能 | 关键规则 |
|----------|------|----------|
| `smart_home_device_control.md` | 设备控制策略 | 亮度默认60%、温度>28°C建议制冷、光照<80lx建议开灯 |
| `smart_home_safety.md` | 安全规则 | 必须通过工具操作、尊重参数边界(亮度0-100, 温度16-30°C) |
| `smart_home_scenes.md` | 场景定义 | sleep/movie/away/home 四场景的设备预设 |
| `smart_home_timer.md` | 定时器策略 | 定时器仅内存存储，重启后丢失 |
| `smart_home_weather.md` | 天气策略 | 基于天气条件智能建议空调设置 |

### 5.4 异常处理（满足评分要求）

| 异常场景 | 处理方式 |
|----------|----------|
| WiFi 连接失败 | 自动重试 3 次，失败后继续运行（使用现有网络） |
| API 超时 | 默认 30 秒超时，返回错误提示用户重试 |
| 工具调用失败 | 返回 JSON 错误信息，Agent 据此回复用户 |
| 设备未找到 | 返回 `AGENT_ERROR_NOTFOUND`，Agent 告知用户 |
| 参数越界 | 自动 clamp（亮度0-100，温度16-30°C） |
| API Key 无效 | 401 错误提示，可在 Settings 页面修改 |
| 内存不足 | 返回 `AGENT_ERROR_NOMEM`，清理后退出 |

---

## 六、多 LLM 后端支持

| 后端 | API 地址 | 默认模型 |
|------|----------|----------|
| DeepSeek | api.deepseek.com/v1 | deepseek-v4-flash |
| Kimi（月之暗面） | api.moonshot.cn/v1 | moonshot-v1-8k |
| 通义千问 | dashscope.aliyuncs.com/compatible-mode/v1 | qwen-plus |
| OpenAI | api.openai.com/v1 | gpt-4o-mini |
| 自定义 | 用户指定 | 用户指定 |

切换方式：LVGL UI Settings 页面下拉选择，或修改 `smart_home_config.h` 重编译。

---

## 七、嵌入式资源与限制

smart_home 运行在 openvela/NuttX 上，核心约束来自 cAGENT 的 Kconfig profile、
编译期 buffer 上限、单次 `agent_run` 运行限制，以及 LVGL/网络/TLS 等平台资源。

### 7.1 cAGENT 容量上限

cAGENT 的编译期上限采用三级优先级：

```text
直接定义 CAGENT_* 宏 > Kconfig CONFIG_CAGENT_* > 代码默认值
```

smart_home 的 Kconfig 会选择 `CAGENT_PROFILE_REACT_DEFAULTS`，用于支持多工具、
Markdown Skill 和 OpenAI-compatible tool calling。主要容量如下：

| 项 | 代码默认值 | Tiny | ReAct / smart_home | 作用 |
|----|-----------:|-----:|-------------------:|------|
| 最大工具数 | 12 | 8 | 16 | 可注册的 LLM tools 数量 |
| 最大 Skill 数 | 8 | 4 | 8 | 可注册的领域策略数量 |
| 最大 context provider 数 | 8 | 4 | 8 | 动态上下文来源数量 |
| 最大 session 数 | 4 | 2 | 4 | 会话槽位数量 |
| 每 session 最大消息数 | 24 | 12 | 24 | 历史消息保留上限 |

smart_home 当前注册 9 个 LLM 可见工具，因此 Tiny 档的 `8 tools` 不够；应使用
ReAct 档，或手动设置 `CONFIG_CAGENT_MAX_TOOLS >= 9`。

### 7.2 上下文与 buffer 预算

cAGENT 将 prompt 相关内存拆成多个 buffer，避免单一“大 context”掩盖真实瓶颈：

| Buffer | 代码默认值 | Tiny | ReAct / smart_home | 用途 |
|--------|-----------:|-----:|-------------------:|------|
| `CAGENT_CONTEXT_BUFFER_SIZE` | 4096 | 2048 | 4096 | 兼容基础值 |
| `CAGENT_SYSTEM_CONTEXT_BUFFER_SIZE` | 4096 | 2048 | 4096 | system prompt、Skill、context provider 输出 |
| `CAGENT_TOOL_SCHEMA_BUFFER_SIZE` | 4096 | 4096 | 8192 | OpenAI-compatible tools schema |
| `CAGENT_MESSAGES_BUFFER_SIZE` | 4096 | 2048 | 4096 | session messages JSON |
| `CAGENT_HTTP_REQUEST_BUFFER_SIZE` | 4096 | 4096 | 12288 | HTTP 请求体 |
| `CAGENT_HTTP_RESPONSE_BUFFER_SIZE` | 4096 | 4096 | 8192 | HTTP 响应体 |

单次 `agent_run` 会申请 request arena，基础大小约为：

```text
system_context + tool_schema + messages + request_arena_extra
```

默认档约为 `4096 + 4096 + 4096 = 12KB`；smart_home 的 ReAct 档约为
`4096 + 8192 + 4096 = 16KB`。HTTP request/response buffer 属于模型 provider
的请求/响应缓冲，不等同于 request arena，但同样会影响联网调用时的内存峰值。

### 7.3 单次运行限制

`agent_limits_t` 和 Kconfig 共同限制每次 ReAct 推理，避免嵌入式设备上无限循环或
长时间占用资源：

| 项 | 代码默认值 | Tiny | ReAct / smart_home | 作用 |
|----|-----------:|-----:|-------------------:|------|
| 最大 ReAct 步数 | 8 | 4 | 10 | 单次请求最多模型/工具迭代轮数 |
| 总超时 | 30000ms | 15000ms | 45000ms | 单次 `agent_run` 总耗时上限 |
| 模型调用超时 | 15000ms | 10000ms | 30000ms | 单次 LLM HTTP 调用上限 |
| 工具调用超时 | 3000ms | 2000ms | 5000ms | 单次本地 tool 执行上限 |
| 输出 token 预算 | 512 | 256 | 768 | 映射到 provider 的 max output tokens |

此外，smart_home 任务栈默认 `CONFIG_SMART_HOME_DEMO_STACKSIZE=32768`。LVGL UI、
网络栈、TLS、文件系统和模型 HTTP buffer 会带来额外平台开销。

### 7.4 smart_home 资源建议

- Goldfish 模拟器建议使用 ReAct 档，便于调试完整 tools schema、多轮对话和 Skill 读取。
- ESP32-S3-BOX-3 真机也使用 ReAct 档起步，因为 9 个工具和 5 个 Markdown Skill 已超过 Tiny 档的工具容量。
- 若出现 `AGENT_ERROR_CONTEXT_OVERFLOW(-8)`，优先检查 system context、Skill 注入量和 `CAGENT_SYSTEM_CONTEXT_BUFFER_SIZE`。
- 若出现 `AGENT_ERROR_LIMIT(-5)`，优先检查 tools schema、messages buffer、session 消息数或工具数量上限。
- `read_skill` 用于降低常驻上下文占用：常用安全策略可以全量注入，场景/天气等长 Skill 可按需读取。
- README 不给出精确 RAM/ROM 占用数字；正式发布前应以 `size`、map 文件或运行期内存统计为准。

---

## 八、技术栈

| 层次 | 技术 |
|------|------|
| 操作系统 | openvela (NuttX RTOS) |
| AI 框架 | cAGENT（自研，ReAct Agent，纯 C 语言，32KB 核心栈） |
| LLM 接口 | OpenAI Compatible API (HTTP + TLS) |
| 默认模型 | DeepSeek V4 Flash |
| 图形界面 | LVGL 9.x + FreeType + MiSans 字体 |
| 网络协议 | WPA2 + DHCP + DNS + HTTPS |
| 硬件目标 | ESP32-S3-BOX-3 (240MHz, 8MB PSRAM, 320×240 LCD) |
| 模拟器 | QEMU goldfish-arm64 |

---

## 九、开源协议与合规

| 文件 | 说明 |
|------|------|
| `LICENSE` | Apache License 2.0 |
| `NOTICE` | 版权归属声明 |
| `THIRD-PARTY-NOTICES` | 第三方软件与资源许可声明（LVGL、libuv、mbedTLS、FreeType、MiSans、Font Awesome Free、lodepng/libpng 等） |

所有自研代码采用 Apache 2.0 协议。`cAGENT` 是本项目内自研 Agent core，
其架构和部分运行时实现经验参考 openvela `packages/ai_agent`。第三方软件
与资源按各自上游许可随项目声明：
- Apache 2.0（mbedTLS）✓
- MIT / permissive（LVGL、libuv、lodepng、libpng）✓
- FTL 或 GPL-2.0-or-later（FreeType）✓
- MiSans 字体许可（MiSans 与子集字体）✓
- SIL OFL 1.1（Font Awesome Free 生成的 LVGL 图标字体数据）✓

---

## 十、演示与日志

### 运行演示

**Console UI 交互示例：**
```
=== Smart Home Agent Demo ===
backend: api.deepseek.com/v1/chat/completions model=deepseek-v4-flash
type 'quit' to exit

home> 打开客厅灯
[Agent] 正在调用 set_light...
[Result] {"ok":true,"room":"living_room","on":true,"brightness":60}
已为您打开客厅灯，亮度设为60%。

home> 我要睡觉了
[Agent] 正在调用 run_scene...
[Result] {"ok":true,...}
已开启睡眠模式：客厅灯关闭，卧室灯调至10%，空调26°C制冷。
```

**LVGL UI 三页面：**
- Panel：设备卡片网格 + 房间筛选 + 控制弹窗（滑块/下拉）
- Chat：气泡对话 + 工具调用追踪卡片 + 屏幕键盘
- Settings：模型后端切换 + API 配置

### AI Coding 日志

完整对话日志见 `logs/` 目录，记录了 AI 辅助开发全过程：
- 架构设计讨论
- 代码生成与审查
- LVGL UI 开发
- 编译错误调试
- 文档编写
