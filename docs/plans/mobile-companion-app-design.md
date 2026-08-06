# 智能家居 Companion App 方案

> 状态：2026-08-05，竞赛 MVP 设计（已按当前 smart_home/cAGENT API 复核，待实施）。
>
> 本文定义自建手机 App 的边界、接口和交付节奏。它补充 `smart_home` 的 LVGL
> 设备端 UI，不替代 cAGENT、Node 或 MCP client。远程工具接入原则以
> `docs/design/cagent-addons-design-rev2.md` 为准。

## 一、目标与产品定位

实现一个 Android 优先、可扩展至 iOS 的家庭控制 Companion App。它让用户在手机上
查看家庭状态、直接执行受控的手动操作、运行场景、与设备端 cAGENT 对话，并了解一次
指令实际执行了什么。

竞赛中它服务于复赛任务 F（可视化 UI），同时把任务 A/B/C/E 的成果用真实用户界面
呈现出来：Skill 场景、跨 Node 设备状态、外部 MCP 能力和 policy 拒绝都能被看见。
但它不是“另一个智能家居中枢”，更不是把 Agent 搬到手机上。

### 1.1 本期范围

页面结构与设备端 LVGL 三页面对齐(见 §4.0);手机特有能力(时间线/离线)为增强:

| 页面/能力 | 对应 LVGL | 用户可以做什么 | 系统必须保证什么 |
| --- | --- | --- | --- |
| 首页/家庭状态 | Panel | 查看房间、灯、空调、传感器、Node 在线状态;设备卡片 + 房间筛选 | 显示设备确认后的状态与更新时间，而非仅显示按钮期望值 |
| 手动控制 | Panel 控制弹窗 | 开关灯、调节亮度/温度、开关空调等已有能力 | 与 Agent 调用相同的设备服务和 policy；操作可追踪、可去重 |
| AI 对话 | Chat | 给 cAGENT 发送自然语言目标、接收最终回复;工具调用卡片 | 一次对话有请求 ID，失败/超时可恢复，不把 API key 交给 App |
| 设置(只读) | Settings | 查看连接状态、模型/工具信息 | 不修改设备端配置,避免手机扩大安全面 |
| 执行时间线 | (App 增强) | 查看本次手动、场景或 AI 指令的关键执行事件 | 事件按一次 run/command 关联，不显示模型内部思维链 |

> 场景能力(睡眠/电影/离家/回家)沿用 LVGL Panel 的场景入口与
> `smart_home_device_run_scene()` 的设备预设,App 端展示友好名称并进入时间线。

### 1.2 明确不做

1. 不在 App 内运行 LLM、Tool Registry、MCP client 或 OpenClaw Node client。
2. 不让 App 直接调用 Node、MCP endpoint 或任意 cAGENT tool name。
3. 不做设备配网、账号体系、家庭成员共享、自动化编排、视频监控、商城和云端远控。
4. 不将“所有远程工具”变成 App 的通用工具列表；App 面向家庭设备和场景，而不是调试器。
5. 不展示 ReAct 原始 prompt、隐式推理过程、token、第三方服务凭据或网络地址。

这些取舍避免手机端工作吞没任务 B/C 的核心实现，也使评委能清晰识别：**决策与权限
仍在 openvela/cAGENT，App 负责可用、可见的交互层。**

## 二、总体架构与职责

采用**云端中转**（对标米家/涂鸦等主流智能家居 App）：设备不直接暴露给手机，
统一经云端服务器中转。云端部署在竞赛演示主机（Linux/树莓派），是手机的
BFF（Backend for Frontend）与协议适配器，不是第二个 Agent。

```text
Flutter Companion App
  ├─ HTTPS REST：快照、手动控制、场景、提交对话
  └─ WSS：设备状态和执行时间线事件
                    │
                    ▼
云端中转服务器（演示主机，Linux）
  ├─ 手机账号/会话鉴权、限流、事件扇出、离线推送
  ├─ App 数据模型 ↔ 设备控制/事件接口 的适配
  ├─ 状态缓存（短期快照）与事件缓冲
  └─ 不保存 LLM/MCP 凭据；不解释自然语言；不执行 policy
                    │  (设备↔云端的受控通道：HTTP/WS)
                    ▼
openvela smart_home（唯一控制权）
  ├─ device_service：设备状态唯一来源、执行确认
  ├─ policy / tool access：手动和 AI 操作的同一安全边界
  ├─ cAGENT：AI 对话、Skill 与 Tool 调用
  ├─ cagent_addons：Node WS、MCP 最小 RPC
  └─ LVGL：设备本地显示与本地控制
```

与主流对照：米家/涂鸦为"手机→云端→设备"（本方案）；Home Assistant 为
"手机→本地网关→设备"。本方案选择云端中转，便于远程访问、多手机一致与
演示（手机无需与设备同局域网）。

### 2.1 控制权划分

| 层 | 可以做 | 不可以做 |
| --- | --- | --- |
| App | 发出用户意图；渲染状态、结果和时间线 | 判定权限；伪造设备成功；访问远程工具/第三方 key |
| 云端 | 验证手机会话；转发受限 App API；缓存短期快照；推送事件；多手机扇出 | 自行控制设备；决定 AI 使用哪个 Tool；保存 MCP OAuth/API key |
| openvela 应用层 | 执行控制；维护状态；调用 policy/cAGENT；产生日志事件 | 信任未鉴权的云端请求 |
| cAGENT/addons | 推理、调用 Tool、访问 Node/MCP Server | 对手机暴露任意内部 Tool RPC |

无论入口是 LVGL、App 手动控制还是 AI 对话，最终设备动作都必须经过同一个
`device_service` 和同一个 policy 检查。只有设备执行成功或收到节点确认后，才发布
`device.state_changed`。这能避免手机 UI 与 Agent 状态各自为政。

这里的"同一 policy"指共用 smart_home 应用层规则引擎，不是让 App 手动命令
伪造 `agent_tool_call_t` 进入 cAGENT。当前 `agent_set_policy_callback()` 只在工具执行链
生效；实施 P0 时应将规则求值抽成 `smart_home_policy_evaluate_command()`，
cAGENT policy callback 和 App/manual adapter 分别调用它，再统一进入 `device_service`。

### 2.2 对现有 smart_home 的最小改造

当前本地工具和 LVGL 可直接读写模拟状态。接云端前应先抽出应用层
`device_service`，由它提供"查询状态、执行命令、运行场景、订阅事件"四类能力。
现有工具回调、LVGL 回调和新建的 Cloud Gateway Adapter 都只调用该服务。

设备端需新增一个**受控的对外接口**（供云端连接）：轻量 HTTP 服务提供
`GET /snapshot`、`POST /command`、`GET /conversations`，或复用/扩展 Node
gateway 的 WS。该接口只对云端开放（共享 token），不直接对手机暴露。

这不是引入新的 cAGENT provider：`device_service` 是业务设备服务，Tool 只是它的
AI 调用适配器。Node/MCP 的注册、调度与生命周期仍遵守 addons 设计文档。

## 三、客户端技术选择

本期使用 **Flutter** 构建一个自有 Android APK：单代码库、Material 3 组件、后续可直接
输出 iOS 包；演示现场无需浏览器地址栏，也比从 Home Assistant/openHAB 大型项目中裁剪
更能体现自研成果。

Flutter 仅包含：REST client、WebSocket client、本地安全存储、状态管理和 UI。推荐目录：

```text
mobile_app/
  lib/
    api/             REST、WebSocket、DTO
    features/home/   首页（对应 LVGL Panel：卡片、房间筛选、控制弹窗）
    features/chat/   AI 对话（对应 LVGL Chat：气泡、工具卡片）
    features/settings/ 设置（对应 LVGL Settings：连接/模型/工具，只读）
    features/timeline/执行时间线（App 增强）
    state/           会话、快照、连接状态
```

在 Flutter 工程尚未创建前，不把 SDK、Gradle 产物或平台二进制提交到现有固件目录。
若时间不足，使用同一套 REST/WSS contract 实现 PWA 作为降级展示；服务端和设备端接口
不因此变化。

## 四、信息架构与交互

### 4.0 页面结构与设备端 LVGL 对齐

App 的页面结构**参考设备端 LVGL 的三页面**(Panel / Chat / Settings,底部导航),
保证"手机看到的就是设备屏上的",降低评审理解成本,也让云端的数据模型
直接复用设备端逻辑:

| LVGL 页面(设备端) | App 页面(手机端) | 对应能力 |
|---|---|---|
| Panel(设备面板) | **首页 / 家庭状态 + 控制** | 设备卡片网格、房间筛选、控制弹窗 |
| Chat(AI 对话) | **AI 对话** | 气泡对话、工具调用卡片、错误气泡 |
| Settings(设置) | **设置** | 连接状态、模型/工具信息(只读) |

App 端在 LVGL 三页基础上**增强手机特有能力**:跨设备快照、执行时间线、离线缓存。
页面底部常驻连接状态(已连接 / 正在重连 / 离线快照),与 LVGL 的 System Status 对应。

### 4.1 首页(对应 LVGL Panel)

设备卡片网格 + 房间筛选,对齐 LVGL 的 `smart_home_lvgl_panel.c`:

- **卡片**:图标(灯/空调/传感器)+ 名称 + 状态(开关/亮度%/温度/风速)+ online 标识;
  每卡片显示 `updatedAt`(区别于 LVGL,手机需要时间戳支撑跨设备一致)。
- **房间筛选**:All / Living / Bedroom 分段控件(与 LVGL 的筛选一致)。
- **控制弹窗**:点击卡片弹出——开关切换、亮度/温度滑块、空调模式/风速下拉、
  设备编辑(名称/房间)、删除;**与 LVGL 控制弹窗同构**。
- **环境传感器栏**:温度/湿度/光照入口(对应 LVGL Panel 底部传感器栏)。
- 提交后先显示"执行中",收到设备确认事件才更新为实际状态(不乐观切换)。

### 4.2 AI 对话(对应 LVGL Chat)

对齐 LVGL 的 `smart_home_lvgl_chat.c`:

- **气泡布局**:用户消息(右侧)+ Agent 回复(左侧)+ 错误气泡(黄色左边框)。
- **工具调用追踪卡片**:可展开查看每次工具调用的状态(运行中/成功/失败)——对应
  LVGL 的 chat_trace 卡片;App 端额外显示友好的工具动作名(Node/MCP 来源)。
- **底部输入栏 + 屏幕键盘**:对应 LVGL 键盘;提交后显示"正在询问..."状态。
- 每条可执行请求附 `runId`,可跳转"执行时间线"(App 增强,LVGL 无)。

### 4.3 设置(对应 LVGL Settings)

对齐 LVGL 的 `smart_home_lvgl_settings.c`,但**只读为主**(配置决策仍在设备端):

- **连接状态**:当前云端/设备连接(对应 LVGL System Status)。
- **模型信息(只读)**:当前后端(DeepSeek/Kimi/...)、模型名、host——显示设备端
  当前配置,不在 App 修改(避免手机改设备配置的安全面)。
- **工具状态(只读)**:本地/Node/MCP 工具启用状态列表(对应 LVGL Tool Access),
  App 只查看,开关仍在设备端或后续版本。

### 4.4 执行时间线(App 增强,LVGL 无)

时间线是面向用户的可审计摘要,而非 LLM 的原始 reasoning。它可以展示:

```text
20:01:02  已收到:"客厅太热了,开风扇"
20:01:03  查询温湿度传感器(Node:sensor-1)
20:01:04  温度 29.1 °C,满足降温条件
20:01:05  打开客厅风扇
20:01:06  设备已确认:风扇开启
20:01:06  已完成
```

允许事件类型限定为用户输入、策略判定结果、场景步骤、工具的友好动作名、节点状态、
设备确认、最终结果和错误码。错误应说明"传感器节点离线"或"该操作未授权",而不是
把底层 JSON、token 或服务端堆栈返回给手机。

页面底部始终显示连接状态:已连接、正在重连、离线快照。离线时禁用控制/场景/AI 发送,
保留最近一次快照并明确标记,绝不伪造成功。
## 五、App API v1

云端中转服务器对 App 只暴露版本化、有限的 REST/WSS API。内部的设备通信可以是
本地 TCP、HTTP 或 message bus adapter，但不得把这种实现细节泄漏给 App。

### 5.1 REST

| 方法与路径 | 用途 | 请求/响应要点 |
| --- | --- | --- |
| `GET /v1/home/snapshot` | 首屏和重连后获取全量快照 | 返回 `revision`、设备、场景、节点摘要和服务端时间 |
| `POST /v1/commands` | 手动设备控制 | `commandId`、`deviceId`、`action`、`arguments`；返回 accepted/rejected，不承诺已执行成功 |
| `POST /v1/scenes/{sceneId}/runs` | 运行场景 | 返回 `runId` 与 accepted/rejected |
| `POST /v1/conversations/{id}/messages` | 提交 AI 自然语言 | `clientRequestId`、`text`；返回 `runId` 与 accepted/rejected |
| `GET /v1/runs/{runId}` | 重连后补齐结果 | 返回 run 状态、用户可见摘要和事件序列 |

示例快照（字段仅表示 contract，不绑定当前模拟设备）：

```json
{
  "revision": 42,
  "generatedAt": "2026-08-05T20:01:06Z",
  "devices": [{
    "id": "living-room-light",
    "name": "客厅灯",
    "room": "客厅",
    "type": "light",
    "online": true,
    "capabilities": ["power", "brightness"],
    "state": {"power": true, "brightness": 60},
    "updatedAt": "2026-08-05T20:01:06Z"
  }],
  "scenes": [{"id": "sleep", "name": "睡眠模式", "enabled": true}]
}
```

`commandId` 和 `clientRequestId` 由 App 生成 UUID；云端与设备至少缓存最近 5 分钟的
处理结果。同一个 ID 的重试必须返回原结果，不能重复开关设备或重复运行场景。

### 5.2 事件流

App 建立 `WSS /v1/events` 后，以 `revision` 作为最后已见版本请求增量；若服务端无法补齐
则推送完整 snapshot。每条事件都含 `eventId`、`revision`、`occurredAt`，并在需要时带
`runId` / `commandId`。

```text
home.snapshot
device.state_changed
node.status_changed
command.accepted | command.completed | command.failed
scene.started | scene.step | scene.completed | scene.failed
agent.run.started | agent.message | agent.action | agent.completed | agent.failed
```

顺序以同一 `runId` 内的 `sequence` 为准；跨 run 不应推断因果关系。App 收到 gap、断线或
未知 revision 时，丢弃本地增量并重新拉取 snapshot。

### 5.3 参数和状态语义

1. 设备列表、capability、动作枚举均由后端声明；App 不硬编码 `set_light` 等 Tool 名称。
2. 手动命令可携带 `expectedRevision`。状态已变化时服务端返回冲突或最新快照，由用户确认
   后重试；不得静默覆盖。
3. `accepted` 表示已通过入口校验并入队；`completed` 才表示设备/Node 的最终结果。
4. 超时、节点离线、policy 拒绝、参数非法使用稳定错误码；App 展示友好文案并可进入
   时间线查看上下文。

## 六、安全、隐私与可靠性

### 6.1 最小安全基线

1. **手机 ↔ 云端**：App 登录云端中转服务器获取会话 token（短期、可撤销）；token 存放
   Android Keystore（iOS 后续使用 Keychain），不写日志、不写截图。竞赛演示可先简化
   为共享配对码，但必须显式标注 demo-only。
2. **云端 ↔ 设备**：设备端受控接口只接受云端连接（共享 token / mTLS），不直接暴露给
   手机或公网。生产形态使用 HTTPS/WSS；竞赛 LAN 若暂以明文调试，必须显式标注为
   demo-only，且仍使用短期配对 token。不得把当前 Node 的 `ws://` 演示选择误用到手机 API。
3. 云端认证后仍由网关 policy 作最终授权。当前 cAGENT 的
   `REQUIRE_CONFIRM` 与 deny 等价，所以 MVP 对敏感动作直接拒绝并给出可理解
   原因；`confirmation_required` + App 二次确认是后续独立的确认协议，
   不列入当前 MVP 验收。
4. API 仅允许本方案列出的资源和动作，设置请求大小、频率、并发 run、单个事件缓存上限。
5. MCP token、LLM key、OpenClaw shared token 只存在其应在的设备受保护配置或受控云端配置中；
   手机上的流量、存储和时间线均不包含它们。

### 6.2 状态一致性与故障恢复

设备状态以 `device_service` 为唯一事实来源。App 的乐观 UI 仅可显示“执行中”，不可预先
切换为“已开启”。Node 断线时，相关设备显示 offline，进行中的 run 结束为部分失败或失败，
并留下可理解的事件。网络重连后按 `revision` 补事件或全量拉取，避免旧状态覆盖新状态。

## 七、实施阶段与验收

| 阶段 | 交付物 | 验收标准 |
| --- | --- | --- |
| P0：状态收敛 | `device_service`、统一 policy 入口、结构化审计事件 | LVGL 与现有本地 Tool 操作同一设备时状态一致 |
| P1：云端 contract | mock 云端、`/snapshot`、命令/场景 API、WSS 事件 | API contract 测试覆盖非法参数、重复 commandId、断线重连 |
| P2：Flutter App | Android APK、三页面（Home/Chat/Settings 对齐 LVGL）+ 时间线、配对与离线状态 | 真机可查看快照并控制至少灯和空调；收到设备完成事件后才更新最终状态 |
| P3：Agent/time line | AI 消息入口、run 事件关联、节点/MCP 结果映射 | 一条跨 Node 或 MCP 的 AI 指令可从手机完整追踪到最终状态 |
| P4：演示固化 | README、架构图、录屏脚本、故障用例 | 90 秒内完成正常控制、场景、AI 调用及一次节点离线失败演示 |

建议的 90 秒竞赛演示：手机先展示家庭快照；手动打开客厅灯并收到确认；运行“回家”场景；
输入“客厅太热了，帮我处理”；App 时间线展示传感器 Node 查询、风扇/空调控制与最终确认；
最后模拟一个 Node 离线，展示系统将失败局限在相关步骤且仍给出明确反馈。

## 八、评审表达与成功标准

答辩中应将 App 表述为“**面向家庭成员的 Companion App**”，重点展示：

1. 手机上的自然语言不是云端黑盒：请求进入 openvela 上的 cAGENT，工具调用与实际状态可追溯；
2. 手动控制与 AI 控制共用 policy 与设备服务，避免绕过安全边界；
3. Node/MCP 的异构能力被收敛成清晰的设备状态和执行结果，手机无需理解协议细节；
4. 断网、Node 离线、重复点击和权限拒绝均有明确、可恢复的体验。

MVP 成功不以页面数量衡量，而以以下闭环衡量：**App 发起 → 网关授权与执行 → 设备/Node
确认 → App 收到一致状态与可读时间线**。该闭环完成后，再考虑通知、家庭成员和远程访问等
产品化能力。
