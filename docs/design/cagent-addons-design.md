# cagent\_addons 技术方案：多设备协作与 MCP 协议扩展

> **已被修订：**本文是 v1 历史设计，仅用于理解演进背景，不再作为实现依据。
> 当前设计事实来源是 [`docs/design/cagent-addons-design-rev2.md`](cagent-addons-design-rev2.md)：
> Node 以 WS/OpenClaw 为主传输、远程工具全量动态注册、MCP 使用设备直连的标准
> Streamable HTTP tools-only Profile，本地 9 个工具保持细粒度，provider 延后评估。

本文档是复赛任务 **B（多设备协作，OpenClaw Node 协议）** 与 **C（MCP 协议扩展）**
的实施方案，定义新包 `packages/cagent_addons/` 的架构、协议、API 与分期计划。

上游规划文档（目标与约束的来源，本文档不重复论证）：

- `docs/plans/multi-device-collaboration-plan.md`：中心协调、边缘确定性执行、安全链在 LLM 之外闭合
- `docs/plans/mcp-extension-plan.md`：设备直连标准 MCP 的受限 Client Profile 与后续 sidecar 边界

## 1. 目标

1. **任务 B**：smart\_home 作为家庭中控（gateway 角色），至少一台独立设备作为
   node 角色接入，node 暴露的工具以命名空间形式出现在 cAGENT 工具表中，LLM
   可跨设备调用（赛题示例：音箱读取温湿度节点数据后控制风扇）。
2. **任务 C**：通过主机侧 MCP Gateway 接入第三方服务（首期高德地图），外部
   MCP 工具经 allowlist 筛选后注册进 cAGENT，完成自然语言调用闭环。
3. 两条链路共享同一套"远程工具桥"抽象，cAGENT core 不做任何修改。

## 2. 定位与设计原则

```text
packages/cAGENT/         Agent core：ReAct loop、工具注册表、policy、session
                         （本方案不修改任何一行）
packages/cagent_addons/    可选扩展包：node 协议 + MCP 桥接（本方案新增）
demos/smart_home/        应用：业务工具、policy、UI、gateway 角色装配
demos/sensor_node/       应用：node 角色 demo（无 LLM，只用协议层）
scripts/                 主机侧辅助：mcp_gateway.py、mock_node.py
```

不可违背的约束：

1. **协议层独立于 cAGENT core 编译**。node 角色设备没有 LLM，不链接 cAGENT。
   只有"把远程工具注册进 agent"的粘合层依赖 cAGENT public API。
2. **粘合层只使用 cAGENT public API**（`agent_register_tool_simple()`、
   `agent_unregister_tool()`、`agent_set_policy_callback()`），不触碰 core
   内部实现；`agent_tool_fn` 的 `user_data` 携带链路上下文。
3. **协议帧格式对齐 openvela 官方实现**（`packages/ai_agent/src/node/`，即
   赛题所称 OpenClaw Node 协议），保证语义兼容、文档可引述；代码为参考其
   协议的最小化重写，不整体移植（官方实现耦合 message\_bus / config\_store /
   ai\_agent 私有 tool\_registry）。
4. 遵循 cAGENT 资源纪律：固定上限表 + Kconfig profile，无界内存增长不允许。
5. JSON 编解码使用 openvela 已有的 cJSON（`apps/netutils/cjson`），不自造。

### 2.1 与官方实现的一处有意偏差：远程工具命名

官方把远程工具命名为 `node.<node_id>.<command>`（含点号）。OpenAI-compatible
后端（DeepSeek 等）要求工具名匹配 `^[a-zA-Z0-9_-]{1,64}$`，点号存在被后端
拒绝的风险。因此 cagent\_addons 注册到 cAGENT 的工具名使用**下划线**：

```text
node_<node_id>_<command>      例如 node_sensor01_get_temperature
mcp_<server_id>_<tool>        例如 mcp_amap_maps_weather
```

这只影响 LLM 可见的工具名；线上协议帧（`command` 字段）与官方完全一致，
因此仍可与官方 gateway/node 互通。node\_id 与 command 在接入时按
`[a-zA-Z0-9_-]` 清洗（同官方 `sanitize_tool_name_part()` 逻辑），且
`node_<id>_<cmd>` 总长限制在 64 字符内。

## 3. 总体架构

```text
        任务 B：多设备协作                          任务 C：MCP 扩展
┌──────────────────────────────┐        ┌──────────────────────────┐
│ demos/sensor_node (QEMU/真机) │        │ 主机: scripts/mcp_gateway │
│  cagent_addons node 协议层      │        │  Python MCP SDK           │
│  本地命令表: 温湿度/风扇       │        │   ├─ MCP client → 高德    │
└──────────────┬───────────────┘        │   └─ HTTP RPC v1 ─────┐   │
               │ WebSocket              └───────────────────────┼───┘
               │ OpenClaw Node 帧                                │ plain HTTP
┌──────────────┴────────────────────────────────────────────────┴───┐
│ demos/smart_home (QEMU goldfish-arm64 / ESP32-S3-BOX-3)           │
│  cagent_addons:                                                     │
│   src/node/   协议层: ws 帧 + OpenClaw 帧编解码 + 连接管理         │
│   src/glue/   粘合层: 远程工具注册/注销/分发/归一化 (depend CAGENT)│
│   src/mcp/    MCP RPC client (depend CAGENT)                      │
│  cAGENT core: ReAct loop / tool registry / policy（不修改）        │
│  smart_home:  本地 9 工具、policy、Console/LVGL UI                │
└───────────────────────────────────────────────────────────────────┘
```

LLM 视角只有一种东西——`agent_tool_t`。本地工具、node 远程工具、MCP 代理
工具共用同一条执行链：

```text
LLM tool_call → cAGENT registry → smart_home policy → cAGENT tool guard
   → 工具 execute 回调
      ├─ 本地工具: 直接执行（现状不变）
      ├─ node_<id>_<cmd>: glue 查节点表 → ws 发 node.invoke.request → 等结果
      └─ mcp_<srv>_<tool>: glue → HTTP POST RPC → mcp_gateway → MCP tools/call
```

## 4. 包结构与构建集成

```text
packages/cagent_addons/
├── Kconfig
├── Make.defs                       # 照 cAGENT 模式：CONFIG 开关 + include 路径
├── CMakeLists.txt
├── LICENSE / NOTICE                # Apache-2.0；NOTICE 说明协议参考 ai_agent
├── README.md
├── include/cagent_addons/
│   ├── node_proto.h                # 帧编解码（纯协议，无平台依赖）
│   ├── node_client.h               # node 角色（连接 gateway、响应 invoke）
│   ├── node_gateway.h              # gateway 角色（depend CAGENT）
│   └── mcp_bridge.h                # MCP RPC client（depend CAGENT）
└── src/
    ├── node/                       # 协议层：不依赖 CAGENT
    │   ├── ws_frame.c              # WebSocket 帧收发（client mask / server 不 mask）
    │   ├── node_proto.c            # evt/req/res 编解码、ID 生成、名字清洗
    │   ├── node_client.c           # node 角色：连接/重连/keepalive/invoke 分发
    │   └── node_gateway.c          # gateway 角色：listen/节点表/pending 表
    ├── glue/                       # 粘合层：depend CAGENT
    │   └── remote_tool.c           # 动态注册/注销、结果归一化、命名空间
    └── mcp/                        # depend CAGENT
        └── mcp_bridge.c            # HTTP POST RPC client + 工具清单拉取
```

Kconfig 选项（裁剪边界即编译边界）：

| 选项                                | 依赖                            | 用途                                   |
| --------------------------------- | ----------------------------- | ------------------------------------ |
| `CAGENT_ADDONS`                   | —                             | 包总开关                                 |
| `CAGENT_ADDONS_NODE`              | CAGENT\_ADDONS                | node 协议层（ws 帧 + 帧编解码），**不依赖 CAGENT** |
| `CAGENT_ADDONS_NODE_CLIENT`       | CAGENT\_ADDONS\_NODE          | node 角色（sensor\_node 使用）             |
| `CAGENT_ADDONS_NODE_GATEWAY`      | CAGENT\_ADDONS\_NODE + CAGENT | gateway 角色（smart\_home 使用）           |
| `CAGENT_ADDONS_MCP`               | CAGENT\_ADDONS + CAGENT       | MCP 桥接                               |
| `CAGENT_ADDONS_MAX_NODES`         | —                             | 节点表容量，默认 4                           |
| `CAGENT_ADDONS_MAX_NODE_COMMANDS` | —                             | 每节点命令数，默认 8                          |
| `CAGENT_ADDONS_RECV_BUF_SIZE`     | —                             | 单帧接收缓冲，默认 4096                       |
| `CAGENT_ADDONS_MAX_PENDING`       | —                             | gateway 并发 invoke 数，默认 4             |
| `CAGENT_ADDONS_INVOKE_TIMEOUT_MS` | —                             | invoke 超时，默认 10000                   |

接入方式照 cAGENT 现有模式：软链接 `packages/cagent_addons` 到 openvela
`packages/`，在两套 defconfig（goldfish-smart\_home、esp32s3-box-3/smart\_home）
中打开对应选项；sensor\_node 使用独立 defconfig，只开 `CAGENT_ADDONS_NODE_CLIENT`。

## 5. 协议层设计（任务 B）

### 5.1 传输与 WebSocket 帧

- node → gateway 方向为 TCP 直连（LAN），node 发起 WebSocket upgrade
  （`GET / HTTP/1.1`、`Sec-WebSocket-Key`、`Version: 13`，期望 `101`）。
- client 帧按 RFC 6455 加 mask，server 帧不加 mask；支持 text(0x01)、
  close(0x08)、ping(0x09)/pong(0x0A)；单帧上限 `CAGENT_ADDONS_RECV_BUF_SIZE`，
  超长帧丢弃并断开（防内存攻击）。
- keepalive：node 每 25s 无流量则发 WS ping；两次超时未收到任何帧判定断线。
- 首期**不启用 TLS**（LAN 演示拓扑）；wss 作为后续可选项预留接口位。
- gateway 侧用 `listen()` + 每连接一个接收 pthread（节点数 ≤ 4，可接受）；
  发送路径加写锁，防止并发 invoke 交错破坏帧流（官方实现踩过此坑，
  见 `node_manager.c` 的 `s_ws_write_mtx` 注释）。

### 5.2 OpenClaw Node 协议子集

三种帧类型，与官方完全一致：

```json
{"type":"evt","event":"<name>","payload":{...}}
{"type":"req","id":"<req-id>","method":"<name>","params":{...}}
{"type":"res","id":"<req-id>","ok":true,"payload":{...}}
{"type":"res","id":"<req-id>","ok":false,"error":{"code":"...","message":"..."}}
```

握手与工具共享时序：

```text
node                              gateway
  │── TCP + WS upgrade ───────────▶│
  │◀── evt connect.challenge {nonce}
  │── req connect ────────────────▶│  params:
  │                                │    minProtocol/maxProtocol: 3
  │                                │    client: {id, displayName, version,
  │                                │             platform, deviceFamily, mode:"node"}
  │                                │    caps: ["node.invoke"]
  │                                │    commands: ["get_temperature", "set_fan", ...]
  │                                │    role: "node", scopes: []
  │                                │    auth: {token}            // LAN 共享口令
  │◀── res ok {type:"hello-ok", server:{connId}}
  │                                │  → glue 把每条 command 注册为
  │                                │    agent 工具 node_<id>_<command>
  │◀── evt node.invoke.request ────│  {id, nodeId, command, paramsJSON}
  │── req node.invoke.result ─────▶│  {id, nodeId, ok, payloadJSON | error}
  │── WS close / 掉线 ────────────▶│  → glue 注销该节点全部工具，
  │                                │    唤醒 pending 中的 invoke 立即失败
```

要点：

- `paramsJSON` / `payloadJSON` 是**字符串化的 JSON**（官方约定），
  收发两侧按字符串字段处理，不嵌套成对象。
- invoke 采用"evt 下发 + req 回结果"的非对称形式（与官方一致）；gateway
  侧用 pending 表按 invoke `id` 关联，等待用 `pthread_cond_timedwait`。
- 官方还支持 `chat.forward`（消息转发），本方案**不实现**——赛题 B 只要求
  工具能力共享。
- token 校验：gateway 比对 `connect.params.auth.token` 与本机 Kconfig/配置
  文件中的共享口令，不符则回 `res ok=false {code:"UNAUTHORIZED"}` 并关闭。

### 5.3 node 角色（被控设备）

node 角色是无 LLM 的确定性执行端，状态机极小：

```text
DISCONNECTED → CONNECTING → WS_UP → CHALLENGED → REGISTERED
     ↑________ 断线/失败，退避 5s/10s/30s 重连 ________│
```

应用通过命令表注册本地能力，invoke 到达时查表执行：

```c
typedef struct {
    const char *command;       /* "get_temperature" */
    int (*handler)(const char *params_json, char *out, size_t out_size);
} caddons_node_command_t;

int caddons_node_client_start(const caddons_node_client_config_t *cfg,
                            const caddons_node_command_t *commands, int count);
void caddons_node_client_stop(void);
```

handler 返回 JSON 字符串，协议层包装为 `payloadJSON`；返回负值则包装为
`error{code:"COMMAND_ERROR"}`。

### 5.4 gateway 角色（smart\_home 侧）

```c
typedef struct {
    uint16_t listen_port;         /* 默认 18790 */
    const char *auth_token;       /* 共享口令，NULL = 不校验（仅调试用） */
    agent_t *agent;               /* 远程工具注册目标 */
} caddons_node_gateway_config_t;

int  caddons_node_gateway_start(const caddons_node_gateway_config_t *cfg);
void caddons_node_gateway_stop(void);
int  caddons_node_gateway_list(char *buf, size_t size);   /* NSH/UI 展示用 */
int  caddons_node_gateway_active_count(void);
```

节点上线/掉线时，gateway 调用粘合层完成工具注册/注销（见第 6 节），并通过
cAGENT event callback 通知 smart\_home UI 刷新（LVGL Panel 显示节点在线状态）。

## 6. 粘合层设计（B/C 共享）

### 6.1 职责

1. 维护 `远程工具名 → 链路后端` 的路由表（node / mcp 两种后端各实现
   `execute(ctx, args_json, out, out_size)` 接口）；
2. 向 cAGENT 动态注册/注销工具，`user_data` 指向路由表项；
3. 结果归一化为 cAGENT 工具 JSON 契约；
4. 统一超时、并发上限与审计日志（trace\_id、工具名、耗时、结果摘要）。

### 6.2 结果归一化

所有远程结果统一包装（与 `mcp-extension-plan.md` §3 约定一致）：

```json
{"ok":true,"source":"node:sensor01","request_id":"...","content":{"temperature":24.6}}
{"ok":false,"error":{"code":"node_offline","retryable":true,"message":"node not connected"}}
```

错误码集合：`node_offline`、`invoke_timeout`、`command_error`、`unauthorized`、
`mcp_unavailable`、`gateway_error`、`limit_exceeded`。`retryable` 供 LLM 决定
重试或换方案。

### 6.3 容量预算

- `CONFIG_CAGENT_MAX_TOOLS`：smart\_home 两套 defconfig 从 16 提升到 **24**
  （9 本地 + ≤8 node 工具 + ≤4 MCP 工具 + 余量）；glue 注册前检查余量，
  满则拒绝并日志告警，绝不溢出注册表。
- 每个 node 工具的 `input_schema_json` 使用保守的通用 schema
  （`{"type":"object","properties":{...}}`，由 node 在 hello 阶段可选携带，
  缺省为空 object）——与官方行为一致，schema 精化是后续优化项。
- invoke 默认超时 10s，小于 cAGENT 单工具超时与 45s ReAct 总预算。

## 7. MCP 扩展设计（任务 C）

### 7.1 架构：sidecar 网关

按 `mcp-extension-plan.md` 方案 C 落地：完整 MCP 协议（JSON-RPC 生命周期、
能力协商、Streamable HTTP、OAuth）由主机侧 `scripts/mcp_gateway.py`
（Python + 官方 MCP SDK）承担；设备端只实现固定版本的轻量 RPC client。

```text
smart_home (设备)                     mcp_gateway.py (主机)            高德 MCP
┌───────────────┐  ① GET  /v1/tools  ┌──────────────────┐  MCP      ┌─────────┐
│ cagent_addons    │ ─────────────────▶ │ allowlist 过滤    │ ────────▶ │ Streamable│
│  src/mcp/      │  ② POST /v1/call   │ schema 缓存       │  HTTP     │ HTTP +   │
│  (HTTP client) │ ◀───────────────── │ 审计/超时/截断    │ ◀──────── │ API key  │
└───────────────┘                    └──────────────────┘           └─────────┘
 QEMU: http://10.0.2.2:18800     真机: 同网段主机 IP，Kconfig/配置文件指定
```

### 7.2 RPC v1 帧（设备 ⇆ gateway）

工具清单（启动时拉取一次 + 手动刷新）：

```json
GET /v1/tools
→ {"version":1,"tools":[
    {"name":"maps_weather","description":"查询城市天气",
     "input_schema":{"type":"object","properties":{"city":{"type":"string"}}},
     "risk":"read_only"}]}
```

调用：

```json
POST /v1/call
{"version":1,"request_id":"...","trace_id":"...","deadline_ms":8000,
 "tool":"maps_weather","arguments":{"city":"北京"}}
→ {"version":1,"request_id":"...","status":"ok",
   "result":{"weather":"晴 26℃"},"error":null}
```

`status` 枚举：`ok` / `denied` / `timeout` / `error` / `limit`，映射到第 6.2
节的归一化错误码。单响应上限 4KB，gateway 负责截断并置 `limit` 标记。

### 7.3 设备端 mcp 模块

```c
typedef struct {
    const char *gateway_host;   /* QEMU 默认 "10.0.2.2" */
    uint16_t    gateway_port;   /* 默认 18800 */
    agent_t    *agent;
} caddons_mcp_config_t;

int  caddons_mcp_start(const caddons_mcp_config_t *cfg);   /* 拉清单并注册 mcp_* 工具 */
void caddons_mcp_stop(void);                             /* 注销全部 mcp_* 工具 */
int  caddons_mcp_refresh(void);                          /* 重新拉取清单 */
```

- 传输为 plain HTTP POST（LAN，无 TLS）；socket 直连 + 手写最小 HTTP/1.1
  请求/响应解析（Content-Length 定界），不引入新 HTTP 库。
- 设备端**不存任何第三方凭据**；高德 API key 只存在于主机 gateway 的
  环境变量中。
- gateway 不可达时 `caddons_mcp_start()` 退化为 0 个 mcp 工具并日志提示，
  smart\_home 其余功能不受影响（与 WiFi 失败继续运行的策略一致）。

### 7.4 主机 gateway 配置

`scripts/mcp_gateway.yaml`（管理员静态配置，模型/用户输入不可修改）：

```yaml
listen: 0.0.0.0:18800
servers:
  - id: amap
    endpoint: https://mcp.amap.com/mcp?key=${AMAP_API_KEY}
    transport: streamable_http
    allowed_tools: [maps_weather, maps_geo, maps_text_search]
    max_result_bytes: 4096
    timeout_ms: 8000
```

allowlist 之外的 MCP 工具不进入 `/v1/tools` 清单，设备端永远看不到。

## 8. 应用集成

### 8.1 demos/sensor\_node（新增）

最小 node 角色 demo，证明"至少 2 台设备"：

- 平台：QEMU goldfish-arm64 独立 defconfig（也可编译到第二块 BOX-3）；
- 链接：`CAGENT_ADDONS_NODE + NODE_CLIENT`，**不链接 cAGENT**；
- 本地命令表（虚拟传感器/执行器，与 smart\_home 的虚拟设备层同一风格）：
  `get_temperature`、`get_humidity`、`get_light_level`、`set_fan`（开关+档位）；
- NSH 命令：`sensor_node <gateway_ip> [port]` 启动连接。

另提供 `scripts/mock_node.py`：主机 Python 实现的同一协议 node，用于开发
联调（无需第二个模拟器），同时作为"协议兼容第三方实现"的证据。

### 8.2 demos/smart\_home 改动点

| 位置                             | 改动                                                        |
| ------------------------------ | --------------------------------------------------------- |
| `src/agent/smart_home_agent.c` | 装配时按 Kconfig 启动 gateway / mcp 模块                          |
| `src/tools/`                   | 不改动本地 9 工具；远程工具由 glue 动态注册                                |
| policy callback                | 增加远程工具规则：node/mcp 工具默认可用，控制类（如 `set_fan`）走与控制类本地工具相同的分组开关 |
| `src/ui/` Console              | 事件时间线区分本地/远程工具调用（source 字段）                               |
| `src/ui/lvgl/`                 | Settings 页工具开关列表动态纳入远程工具；Panel 页显示在线节点数                   |
| `res/skills/`                  | 新增/更新 Skill：跨设备场景策略（如"温度高于阈值时开风扇"），明确 remote 工具使用规则       |

`smart_home_state_t` 并发边界不变：node gateway 的接收线程不直接碰业务
状态，invoke 结果经 cAGENT 工具回调返回；UI 所需的节点状态经
`caddons_node_gateway_list()` 快照读取。

### 8.3 端到端演示剧本（对应赛题示例）

```text
用户: "看看卧室现在热不热，热的话把风扇打开"
  → LLM 调 node_sensor01_get_temperature（gateway → sensor_node → 返回 29.5℃）
  → LLM 推理: 高于 28℃ 阈值（Skill 中定义）
  → LLM 调 node_sensor01_set_fan {on:true, level:2}
  → 回复用户: "卧室现在 29.5℃，已为您打开风扇 2 档"

用户: "明天北京天气怎么样，适合开窗通风吗"
  → LLM 调 mcp_amap_maps_weather {city:"北京"}（→ mcp_gateway → 高德 MCP）
  → 回复用户天气与建议
```

## 9. 资源预算（ESP32-S3-BOX-3 目标）

| 项               | 预算                         | 说明                           |
| --------------- | -------------------------- | ---------------------------- |
| gateway 接收线程    | 8KB 栈 × (1 listen + ≤4 连接) | 复用现有网络线程模型                   |
| 单帧接收缓冲          | 4KB                        | 智能家居指令远小于此                   |
| 节点表 + pending 表 | < 2KB 静态                   | 4 节点 × 8 命令                  |
| 工具 schema 增量    | \~200B × ≤12 远程工具          | CAGENT\_MAX\_TOOLS=24 配套     |
| mcp 模块          | 4KB 响应缓冲 + 6KB 栈           | HTTP 短连接，无常驻线程               |
| Flash 增量        | 估计 < 40KB                  | ws + 协议 + glue + mcp + cJSON |

sensor\_node（纯协议层）：目标总增量 < 24KB Flash、< 20KB RAM，可在无 PSRAM
配置上运行。

## 10. 安全模型

1. 信任边界（沿用 `mcp-extension-plan.md` §8）：LLM 输出、node 上报数据、
   MCP 文本均不可信，只能作为数据，不能修改 policy/allowlist/配置。
2. node 接入鉴权：共享 token + LAN；token 经 Kconfig 或 `/data` 配置文件
   注入，不硬编码进仓库。
3. node 上报的 `commands` 列表即该节点的 allowlist 上限；invoke 的
   `command` 必须在注册表内，未知命令直接拒绝。
4. 远程工具全部经过 `agent_set_policy_callback()` 与 tool guard，与本地
   工具同一安全链；LVGL 设置页可逐个禁用。
5. 高风险动作确认、审计导出等沿用既有规划，不在首期新增。

## 11. 验收用例

| 用例                   | 预期                                                |
| -------------------- | ------------------------------------------------- |
| sensor\_node 上线      | smart\_home 日志出现节点注册；`node_sensor01_*` 工具对 LLM 可见 |
| 跨设备调用                | "温度高开风扇"剧本完整走通，Console/LVGL 显示远程调用链               |
| node 掉线              | 其工具从 schema 消失；进行中的 invoke 立即失败（非等满超时）            |
| node 重连              | 同名工具重新注册，无重复项、无泄漏                                 |
| 错误 token             | 拒绝注册并关闭连接，日志记录                                    |
| 远程调用超时               | 10s 返回 `invoke_timeout`，LLM 收到结构化错误并可降级回答         |
| MCP 天气查询             | "北京天气"走通 mcp\_amap\_maps\_weather，结果含 source 标记   |
| gateway 不可达          | smart\_home 正常启动，无 mcp 工具，其余功能不受影响                |
| 未 allowlist 的 MCP 工具 | 不出现在设备工具表                                         |
| 禁用某远程工具              | schema 不含该工具；旧调用被 guard 拒绝                        |

## 12. 分期实施

- **P1 协议层 + node demo**：ws 帧、协议编解码、node\_client、sensor\_node
  app、mock\_node.py；主机 loopback 互通测试。
- **P2 gateway + glue（任务 B 完成）**：node\_gateway、remote\_tool 粘合、
  smart\_home 集成、QEMU 双实例/host 混合拓扑、跨设备剧本、验收用例 1-6。
- **P3 MCP 桥（任务 C 完成）**：mcp\_gateway.py（高德）、设备端 mcp 模块、
  验收用例 7-9；文档与演示录制。
- **P4 真机与打磨**：BOX-3 双机或 BOX-3+QEMU 演示、LVGL 节点状态展示、
  复赛增量文档定稿。

依赖关系：P1 不依赖 cAGENT 可先行；P3 与 P2 弱耦合（共用 glue），
P2 的 glue 稳定后 P3 主要是主机侧工作。

## 13. 非目标

1. 不修改 cAGENT core；不在 MCU 上实现完整 MCP 协议（JSON-RPC 生命周期、
   能力协商、SSE、OAuth）。
2. 不实现 node 间 P2P 直连、不实现 `chat.forward` 消息通道。
3. 首期不做 wss/TLS、不做跨家庭联邦与多用户授权。
4. 不把 MCP 当作设备实时总线；设备控制仍走 node 链路或本地工具。
5. sensor\_node 不接真实传感器驱动（沿用虚拟数据，真传感器是后续优化项）。

## 14. 参考资料

- 官方 OpenClaw Node 实现：`packages/ai_agent/src/node/node_client.c`、
  `node_manager.c`（协议帧语义来源）
- `docs/plans/multi-device-collaboration-plan.md`（架构与安全约束）
- `docs/plans/mcp-extension-plan.md`（MCP 边界、RPC v1 草案、安全模型）
- cAGENT public API：`packages/cAGENT/include/cagent/tools.h`、`policy.h`、
  `runtime.h`
- [MCP 官方文档](https://modelcontextprotocol.io/docs/learn/architecture)
- [高德地图 MCP Server](https://lbs.amap.com/api/mcp-server/gettingstarted)
