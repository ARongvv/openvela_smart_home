# SmartHome AI Agent 复赛增量说明

> 本文记录相对初赛交付的功能与工程增量，面向复赛评审、演示和复现。
> 初赛基线见 [deliverable_preliminary.md](contest/deliverable_preliminary.md)。
> 文中“已验证”只表示已经获得对应真机或 Goldfish 双模拟器的运行证据；“待压测”不作为
> 已完成能力宣称。

## 1. 复赛目标

初赛重点是让 LLM Agent 在 ESP32-S3-BOX-3 与 Goldfish 上完成本地智能家居控制。复赛将
系统从“单一设备上的 AI 面板”扩展为一个资源受限的家庭中控：

- 用户可通过 Console、LVGL 和局域网手机端入口访问同一业务状态与 Agent 路径；
- Hub 可以接入独立 Node 设备，并将其能力动态注册为 Agent 工具；
- MCP、Node、本地工具与 Skill 都能被统一发现和治理；
- 在 ESP32-S3 的 SRAM/PSRAM 约束下，为网络、TLS、LVGL 与异步任务划分内存边界。

```text
Console / LVGL / Mobile App
             |
             v
        Smart Home Hub
  device_service + cAGENT + registry
      |                 |              \
      |                 |               \ HTTP + WebSocket
      |                 |                \-- Mobile App
      |                 |
      |             MCP bridge
      |
      +-- Node gateway (WebSocket, token)
               |
          sensor_node / real Node
```

## 2. 增量概览

| 方向 | 初赛基线 | 复赛增量 | 当前状态 |
|---|---|---|---|
| BOX-3 显示 | 可启动的 LVGL UI | ILI9341 显示极性、RGB 顺序与像素搬运修复 | 真机验证 |
| 中文显示 | 静态/降级字体路径 | FreeType 加载 LittleFS 中的 MiSans 字体 | 真机加载验证 |
| 多入口 | Console 与 LVGL | 面向 App 的 HTTP/WS gateway、异步 run 语义 | 接口与基础路由已实现，Chat 并发待压测 |
| 设备扩展 | Hub 内置虚拟设备 | WebSocket Node gateway、sensor_node、动态远程工具 | 双模拟器注册链路已验证 |
| 工具治理 | 静态本地工具 | registry 只读目录；本地工具可开关，Node/MCP 只展示 | 已实现 |
| 模型配置 | 单一/少量预设 | OpenAI-compatible 后端预设，包含 DeepSeek 与 MiMo | 已实现，按密钥和网络验证 |
| 资源治理 | 常规堆与线程栈 | SRAM/PSRAM 分层、专用 bulk pool、区域与堆预算日志 | 已实现，真机长期压测中 |
| 平台验证 | 单 Hub 模拟或真机 | Goldfish Hub/Node 双实例与 emulator `redir` 联调 | 注册链路已验证 |

## 3. 真机显示与交互质量

### 3.1 ILI9341 显示修复

针对 BOX-3 上出现的黑白反相、红蓝交换、文本横线和局部花屏，复赛完成了板级显示链路的
逐层定位与修复：

1. 将控制器显示反色命令改为 `ILI9341_DISP_INVERSION_OFF`，恢复黑白极性；
2. 调整 `ILI9341_MEMORY_ACCESS_CONTROL` 的 BGR 位，使 LVGL RGB565 数据按面板正确解释；
3. 参考其他板级 LCD 驱动，修正显示区域写入时的像素数据搬运方式，避免把缓冲区长度和
   像素数量混用；
4. 保持双缓冲和 DMA/cache 相关路径的一致性，消除刷新过程中的横线与局部异常。

修复后，`box3_lcd_test` 的红、绿、蓝、黑、白显示均与预期一致，LVGL 画面恢复可读。
相关实现位于 `board/esp32s3-box-3/src/esp32s3_board_lcd_ili9342c.c`。

### 3.2 FreeType 与运行时资源

BOX-3 `smart_home` defconfig 启用 `CONFIG_LV_USE_FREETYPE=y`，LVGL 从 LittleFS 的
`/data/res/fonts/MiSans-Normal.ttf` 创建多字号字体。数据镜像同时包含字体、图标、Skill
和 MCP bridge 配置；构建脚本可通过 `WITH_ICONS=1` 生成对应 LittleFS 镜像。

这使中文字体不再依赖小型内置位图字库。字体、图标、Skill 均采用运行时资源路径，资源
更新无需改动 Agent 逻辑。完整字体文件会占用较多 flash，当前默认优先打包常规字重；若
空间受限，可使用字体子集化脚本生成业务字集。

## 4. 从单机 Agent 到家庭中控

### 4.1 统一业务入口

复赛将设备状态与执行入口收敛到 Hub 侧。Console、LVGL 与手机端不应各自维护一份设备
状态或各自直接调用模型；它们通过同一个 `smart_home_agent_app`、`device_service` 与
Agent run 路径观察和改变状态。这样一次命令的 revision、历史记录、运行 ID 与事件才能
在不同入口之间对应。

App Bridge 使用 Bearer token 鉴权，并提供以下稳定业务接口：

| 接口 | 用途 |
|---|---|
| `GET /v1/home/snapshot` | 首屏全量设备和环境状态 |
| `POST /v1/commands` | 设备直接控制，返回 revision |
| `GET /v1/history` | 状态变更事件历史 |
| `GET /v1/catalog/tools`、`/v1/catalog/skills` | 面向用户展示当前能力目录 |
| `POST /v1/conversations/{id}/messages` | 创建异步 Agent run |
| `GET /v1/runs/{runId}` | 查询异步 run 状态与结果 |
| `GET /v1/events` | WebSocket 增量事件、回执与心跳 |

HTTP 负责快照、命令提交、历史补齐与 run 查询；WebSocket 只承担状态变化和异步执行事件。
接口设计与实施细节见 [gateway-http-websocket-plan.md](plans/gateway-http-websocket-plan.md)。

### 4.2 工具与 Skill 的可见性和治理

cAGENT registry 新增只读遍历能力，Hub 基于它生成动态工具目录。目录区分本地、Node 与
MCP 来源：

- 本地工具可由用户在 Settings/Console 中启用或禁用；
- Node 与 MCP 工具只读展示，其在线状态和生命周期分别由 gateway/bridge 管理；
- Skill 作为 Agent 策略上下文展示给用户，`read_skill` 仍是受控的按需读取入口；
- `run_scene` 不再以硬编码场景表作为唯一来源，而是读取场景 Skill 后执行对应策略。

该机制既避免把远端输入直接当作可信配置，也让用户能理解“当前 Agent 可以做什么”。

### 4.3 多模型配置

模型层保持 OpenAI-compatible HTTP 协议抽象，后端预设由
`demos/smart_home/src/config/smart_home_backends.c` 管理。复赛新增 MiMo：

```text
https://api.xiaomimimo.com/v1/chat/completions
默认模型：mimo-v2.5
```

DeepSeek 与 MiMo 共享统一的超时、工具调用和运行时密钥加载路径。密钥只应保存在目标设备
运行时 secrets 文件中，不写入 defconfig、镜像示例或日志。

## 5. 独立 Node 设备接入

### 5.1 Node Gateway

Hub 启用 `CONFIG_SMART_HOME_NODE_GATEWAY=y` 后在 `0.0.0.0:18790` 监听 WebSocket。
Node 通过共享 token、challenge/connect 握手和 protocol v3 注册自身命令；gateway 为每个
连接维护 generation，并将命令动态映射进 cAGENT registry。连接掉线或同 ID 重连时，旧工具
会按生命周期注销，避免悬空远程调用。

`demos/sensor_node` 是不依赖 LLM、LVGL 或 cAGENT 的独立 Node 示例，可提供温度读取和
风扇控制 profile。它把真实设备适配、配置解析、命令 schema 和 WebSocket Node client 分层，
后续可用实际传感器/执行器替换模拟设备层。

### 5.2 双 Goldfish 联调

Hub 与 Node 是两个独立 QEMU 用户网络实例，即使二者均显示 `eth0=10.0.2.15` 也属正常。
Node 的 `10.0.2.2:18790` 先到宿主机，再使用 Hub emulator console 的
`redir add tcp:18790:18790` 转发至 Hub guest。

已验证 Node 能完成：

```text
connecting -> ws-up -> challenged -> registered
```

`adb forward` 不适用于该 guest-to-host-to-guest 链路。每个 `node_id` 只能运行一个
实例；两个同名 `living_fan` 会被 Hub 的“新连接替换旧连接”逻辑相互踢下线。完整复现步骤
见 [sensor_node README](../demos/sensor_node/README.md) 与
[Node gateway 联调说明](../demos/smart_home/docs/node-gateway.md)。

## 6. 面向 ESP32-S3 的资源治理

### 6.1 内存分层原则

ESP32-S3 同时具有内部 SRAM 与 16 MiB PSRAM，但“启用 PSRAM”不等于每个 `malloc()` 或
pthread 栈都会自动放入 PSRAM。复赛按访问属性而不是按对象大小划分：

| 放置策略 | 对象 |
|---|---|
| 固定 SRAM | 中断/DMA 相关对象、Wi-Fi/网络关键路径、短栈 bridge worker、MCP worker |
| 优先 PSRAM | LLM 请求/响应、App HTTP/WS 帧、历史/快照 JSON、LVGL framebuffer |
| 受控 PSRAM 栈 | App Chat 64 KiB worker、Node gateway 的较大 worker 栈；仅限非 ISR、非 DMA 路径 |

BOX-3 配置保留 256 KiB PSRAM bulk pool。大块瞬态缓冲或专用栈申请失败时，App Bridge 返回
受控的资源不足错误，而不是让其挤占 TLS 与网络关键路径的内部 SRAM。

### 6.2 运行时观测与稳定性边界

系统增加 `mallinfo()` 堆预算日志，记录 bridge worker 创建、模型请求/响应分配、TLS 建连和
请求结束时的空闲堆与最大连续块；同时使用 `esp32s3_ptr_extram()` 输出关键对象的 SRAM/PSRAM
归属。该方式用于验证“计划放入 PSRAM”的对象确实没有悄然回落到 SRAM。

当前结论是：Console 模式是网络与 LLM 的稳定对照组；LVGL、App Bridge、TLS 与 Node 同时
运行时仍需重复压测，重点观察第二次及连续 LLM 请求、线程栈水位和 PSRAM pool 余量。SMP
双核配置保留为单独实验配置，默认 BOX-3 仍采用单核配置，不将实验性并发能力作为交付前提。
详细策略见 [esp32s3-memory-placement.md](../demos/smart_home/docs/esp32s3-memory-placement.md)。

## 7. 验证与复现

### 7.1 BOX-3 真机最小演示

1. 使用 `smart_home` defconfig 构建并烧录固件；
2. 使用 `make_box3_littlefs_data_image.sh` 生成并烧录 LittleFS 数据分区；
3. 配置 Wi-Fi，确认 `wlan0` 已获得 IP；
4. 启动 `smart_home`，确认 MiSans 字体加载、屏幕颜色正确、Panel/Chat/Settings 可显示；
5. 在 Console 对照模式发起一条 LLM 控灯请求，记录 TLS 与工具调用结果；
6. 用携带 App Bridge token 的 `curl` 验证 snapshot、commands、history 和 catalog 接口。

### 7.2 Hub/Node 最小演示

1. 分别启动 Goldfish Hub 与 `sensor_node`；
2. Hub 启动后确认 `gateway listening on 0.0.0.0:18790`；
3. 在宿主机通过 Hub console 建立 `redir tcp:18790:18790`；
4. Node 侧运行一次 `sensor_node`，观察其停在 `registered`；
5. 在 Hub Console 模式执行 `node status`，确认出现对应 `node_*` 工具；
6. 通过 Agent 对话请求温度或风扇动作，核对 Node handler 的执行与返回。

## 8. 当前限制与复赛后工作

| 项目 | 当前边界 | 后续工作 |
|---|---|---|
| App Chat | 已具备异步 run 接口与事件模型，LLM 并发/连续请求仍在压测 | 完成手机端真实 HTTP/WS client、重连与断线补偿验收 |
| LVGL + LLM | LVGL 显示与字体已修复，和网络服务共存的长期稳定性未冻结 | 采集栈水位、重复请求成功率和帧刷新指标 |
| Node 互联 | 单 Node 注册链路已验证；同 ID 重连有明确替换语义 | 完成多 Node 同时在线、远程工具调用和掉线恢复回归 |
| 传输安全 | Node 演示使用可信局域网 `ws://` 与共享 token | 生产场景引入 TLS、设备身份和更细粒度准入控制 |
| SMP | 仅作为实验配置 | 在可稳定启动、可观测绑核和压力测试通过后再评估默认启用 |

## 9. 复赛价值

复赛增量的核心不是简单增加云端接口或演示设备，而是把 AI Agent 放进一个更接近真实 AIoT
中控的约束环境：显示、触摸、网络、云端模型、独立 Node、手机端和内存预算必须同时成立。
项目由此从“能听懂一句自然语言的单机 Demo”，演进为具有多入口、可扩展设备能力、受控资源
模型和可复现联调路径的 openvela 智能家居 Hub。
