# cagent\_addons 设计修订 v2：WS Node、标准 MCP 直连与全量远程工具注册

> 状态：2026-08-05，基于任务 B/C 的实现讨论修订。
>
> 本文是 `docs/design/cagent-addons-design.md`（v1）的当前设计事实来源。v1 中未被
> 本文明确替换的 OpenClaw 帧语义、pending 表、结果归一化和安全链仍然有效。

## 一、目标、范围与结论

目标是在不把 cAGENT 变成完整网络框架的前提下，完成：

1. 任务 B：至少两个 OpenClaw Node 共享工具能力并完成跨设备协作；
2. 任务 C：通过 MCP 接入外部能力（首期为高德天气/地点服务）；
3. 保持 QEMU 与 ESP32-S3-BOX-3 的可演示、可复现和可测试性。

本期决定如下：

| 主题                   | 当前决定                                      | 原因                                                                  |
| -------------------- | ----------------------------------------- | ------------------------------------------------------------------- |
| Node 主传输             | **WebSocket over TCP**                    | 与 openvela `ai_agent` 的 OpenClaw Node 参考实现兼容；两节点比赛演示不引入 broker 运维成本 |
| Node 扩展              | 定义 transport 抽象；MQTT/BLE 只预留接口            | 协议语义与传输解耦，但不让 P1 被第二套 transport 阻塞                                  |
| Node 工具暴露            | **全量动态注册** `node_<id>_<command>`          | 工具语义清晰、LLM 参数准确率和演示可读性优先                                            |
| MCP 设备端              | **标准 MCP Streamable HTTP tools-only client** | 保持标准 JSON-RPC 生命周期；固定 MVP Profile，不承诺兼容任意 transport 或 server |
| MCP 主机端              | **MVP 不需要 sidecar**                         | QEMU 可直连主机 MCP Server；sidecar 是 OAuth/stdio/复杂 server 的后续适配层       |
| 本地工具                 | 保留现有 9 个细粒度工具                             | 不牺牲工具准确率、独立启停、policy 和 LVGL 可解释性                                    |
| cAGENT tool provider | **本期不实现**，保留为规模化演进                        | 当前远程工具上限可控，普通 registry 更直接、测试面更小                                    |

一句话：本期采用“**WS/OpenClaw + 全量远程工具注册 + 标准 MCP 直连**”；provider
是工具规模或来源复杂度真正超过静态 registry 上限后的通用解，而不是任务 B/C 的前置条件。

## 二、Node：保持 WS/OpenClaw 兼容，传输层可替换

### 2.1 为什么本期选择 WebSocket

`ai_agent` 的 Node 参考实现使用 WebSocket：Node 与 gateway 建立长连接，
以 OpenClaw `evt / req / res` 帧交换 `connect`、`node.invoke.request` 和
`node.invoke.result`。本期延续这一线协议，而不是把 MQTT 作为实现前提。

| 维度    | 本期 WS                   | 后续 MQTT                  | BLE（后续）           |
| ----- | ----------------------- | ------------------------ | ----------------- |
| 适合阶段  | 两节点比赛演示、官方互通            | 多节点家庭网关、broker 已就绪       | 电池传感节点            |
| 连接与掉线 | 长连接、ping/pong、socket 关闭 | broker、QoS、LWT、retain    | GATT/L2CAP 连接事件   |
| 工程成本  | 自实现最小 RFC 6455 帧        | 引入 paho MQTT 与 broker 配置 | MTU 分片/重组与 BLE 适配 |
| 本期状态  | **P1 实现**               | 接口预留                     | 接口预留              |

这里“保持兼容”指 OpenClaw 应用层帧语义与 WS framing 兼容，不要求在首期实现
`wss://`、复杂代理或全部 RFC 6455 扩展。

### 2.2 分层与接口

`node_proto` 只处理 OpenClaw JSON 帧；transport 只处理连接、字节帧收发和关闭。
Node client/gateway 依赖 transport 抽象，不直接依赖 WebSocket、MQTT 或 BLE。

```text
node_client / node_gateway
  ↕  OpenClaw evt / req / res
node_proto
  ↕  transport message callback
transport.h
  ├── ws_transport.c       P1，WebSocket over TCP
  ├── mqtt_transport.c     预留，MQTT topic 映射
  └── ble_transport.c      预留，Notify / Write + 分片
```

建议的内部接口保持小且不泄漏 agent 类型。接口使用逻辑 peer 表达 gateway 多连接，
也允许未来 MQTT 用 node id/topic 映射逻辑 peer：

```c
typedef struct caddons_transport_peer caddons_transport_peer_t;

typedef enum {
    CADDONS_TRANSPORT_CONNECTED,
    CADDONS_TRANSPORT_MESSAGE,
    CADDONS_TRANSPORT_DISCONNECTED,
    CADDONS_TRANSPORT_ERROR,
} caddons_transport_event_t;

typedef void (*caddons_transport_event_fn)(
    void *user_data,
    caddons_transport_peer_t *peer,
    caddons_transport_event_t event,
    const void *payload,
    size_t payload_len);

typedef struct {
    int  (*start_client)(void *ctx, const char *endpoint);
    int  (*start_server)(void *ctx, const char *endpoint);
    int  (*send)(void *ctx, caddons_transport_peer_t *peer,
                 const void *payload, size_t payload_len);
    void (*close_peer)(void *ctx, caddons_transport_peer_t *peer);
    void (*stop)(void *ctx);
} caddons_transport_ops_t;
```

P1 的线程和所有权契约固定如下：

1. WS gateway 使用一个 accept 线程 + 每 peer 一个 reader 线程；Node client 使用一个
   connect/read worker；每个 peer 的发送路径有独立互斥锁。
2. `CADDONS_TRANSPORT_MESSAGE` 的 payload 只在 event callback 返回前有效；上层需要排队或
   跨线程持有时必须自行复制。
3. event callback 运行在对应 reader 线程，禁止阻塞；JSON 解析、catalog mutation 和
   command 执行都要投递到上层受限 worker。
4. `stop()` 先停止接收新连接、关闭所有 peer 以打断 I/O，再 join accept/connect 与全部
   reader 线程；返回后不再产生任何 callback。

transport 回调给上层的是完整 OpenClaw JSON payload；`node_proto` 不知道底层是 WS、
MQTT 还是 BLE。回调不得在持有 transport 发送锁或连接表锁时执行。

默认端点同时在步骤 0 的头文件/Kconfig 中冻结：Node gateway 使用
`ws://<gateway-host>:18790/`、WS path `/`、OpenClaw protocol version 3。host/port/path
都允许运行时覆盖；共享 token 不提供非空 Kconfig 默认值。

### 2.3 轻量 WebSocket 实现范围

P1 只实现任务 B 所需的 RFC 6455 子集：

1. Node client 发起 HTTP Upgrade；gateway 验证 Upgrade 和 `Sec-WebSocket-Key`。
2. client → gateway 的 text frame 必须 mask；gateway → client 的 text frame 不 mask。
3. 支持 text、ping、pong、close；P1 只接受未分片的单帧文本消息。
4. 帧 payload 上限由 `CAGENT_ADDONS_RECV_BUF_SIZE` 控制，默认 4KB；超过上限或
   非法 length/mask/opcode 立即 close，绝不按远端长度分配内存。
5. gateway 每连接维护一个受限状态对象；Node 侧只保留一个连接和一个 reader。
6. 同一连接的发送路径加锁，避免多个 `node.invoke.request` 帧字节交错。
7. ping/pong 超时或 socket 断开时标记 node offline，并立即唤醒该 node 的 pending invoke。

首期使用 `ws://` 仅限可信 LAN 演示，并在 OpenClaw `connect` / gateway challenge 中
校验共享 token。`wss://` 通过 transport 的 endpoint/TLS 配置预留；不要为了首期
把 mbedTLS、证书时间同步和复杂握手风险带入 P1。

连接与调用状态机：

```text
Node: DISCONNECTED → TCP_UP → WS_UP → CHALLENGED → REGISTERED
Hub : ACCEPTED → WS_UP → CHALLENGED → REGISTERED → OFFLINE

invoke: 创建 pending(id) → 发送 node.invoke.request
        → node.invoke.result 匹配 id → 唤醒等待者
        → 超时 / close → 失败并释放 pending
```

`paramsJSON` 和 `payloadJSON` 仍是字符串化 JSON。Node gateway 需要保留参考实现的
数值归一化：LLM 将数字错误地编码为字符串时，在发送前转换为 JSON number。

### 2.4 MQTT/BLE 的演进接口

MQTT 不是删除，而是替换 WS transport 的未来实现：同一 OpenClaw JSON payload 可映射到
`req`、`evt/<node_id>` 等 topic；QoS、LWT、retain 和 ACL 属于 MQTT transport 自身。
BLE 则需要在 transport 内完成 MTU 分片/重组，上层不感知分片。

在 WS P1 验收前，不实现 `mqtt_transport.c` 或 `ble_transport.c` 的业务逻辑；保留
头文件、配置入口和明确的 `AGENT_ERROR_NOTSUP` 即可。这样“通信层解耦”是可验证的
边界，而不是一次性实现三套没有测试的协议。

### 2.5 Node 传输验收

- host gcc 下以 mock gateway/node 验证 Upgrade、mask、ping/pong、close 和超长帧拒绝；
- 两个进程通过 WS 完成 `connect → commands → invoke → result`；
- 并发两个 invoke 时帧不交错，结果按 `id` 正确关联；
- node 异常断开时，等待中的 invoke 立即失败，不等待完整超时；
- 同一 `node_proto` 单测不依赖 NuttX、cAGENT 或具体 transport。

## 三、工具模型：保留本地细粒度，动态注册远程工具

### 3.1 本地工具不收敛

现有 `set_light`、`set_ac`、`run_scene`、`get_home_status` 等 9 个工具保持原样，
不合并为 `device_control(action, params)` 或三个聚合工具。理由：

1. 单一职责的 schema 更利于当前模型稳定生成正确参数；
2. `set_light` 与 `set_ac` 可独立禁用、审计和制定 policy；
3. LVGL Tool Access 与演示日志能直接表达动作语义；
4. 改造现有 Skill、UI、README 的成本高，且本期无对应收益。

当远程工具规模大到超过容量时，只压缩远程侧，例如 `node_call(node, command, args)`；
本地高频业务工具不因此退化。

### 3.2 当前注册预算

本期容量目标：

```text
9 local + 最多 8 node + 最多 4 MCP = 最多 21 tools
```

因此 smart\_home 的 defconfig 必须显式设置 `CONFIG_CAGENT_MAX_TOOLS >= 24`。
当前 ReAct profile 默认值为 16，不能仅在文档中假定“槽位足够”。工具 schema 的 8KB
上限也必须用真实 description/schema 验证；不能仅按“每工具 250B”估算，因为 AC 与
MCP 的 JSON Schema 可能明显更大。

验收时同时检查：`CAGENT_TOOL_SCHEMA_BUFFER_SIZE`、OpenAI HTTP request buffer、模型
工具选择准确率和工具数量上限。超过预算时，先限制远端 allowlist 或改用远端聚合工具，
而不是合并本地工具。

### 3.3 远程工具注册方式

Node 上线或 MCP `tools/list` 发现工具后，由 glue 使用完整 `agent_tool_t` 调用
`agent_register_tool()`：

```text
Node connect / MCP tools/list
  → glue 校验工具元数据、名称、数量和 schema
  → 分配并持有 agent_tool_t + name/description/schema/context
  → agent_register_tool()
  → cAGENT schema cache 自动标记 dirty

LLM tool_call
  → agent_tool_execute()
  → remote-tool glue callback
  → Node WS invoke 或 MCP tools/call
```

Node 名称采用 `node_<node_id>_<command>`，MCP 名称采用
`mcp_<server>_<tool>`；只允许 `[A-Za-z0-9_-]`，禁止使用官方参考实现中的点号工具名，
避免 OpenAI-compatible 后端拒绝 function name。

`agent_register_tool()` 对定义做**浅拷贝**。因此 glue 必须拥有 name、description、
schema 和 user\_data，直到注销完成；绝不能把 JSON 解析临时字符串或栈上 `agent_tool_t`
传入后立即释放。

### 3.4 生命周期、并发与 UI

当前 cAGENT 的注册/注销 API 会修改固定 `tools[]` 和 schema cache，但并不自行与
`agent_run()` 的整段执行锁协调。P2 必须引入应用层 mutation queue：

```text
网络线程收到上线/下线/发现结果
  → 仅更新 glue catalog 并投递 mutation
agent worker 空闲时
  → 顺序 register / unregister / set_enabled
  → 再允许下一次 agent_run
```

不要在 Agent 正在运行、或某个远程工具 callback 正在使用其 context 时直接
`agent_unregister_tool()`。注销必须先阻止新调用、等待/取消对应 pending invoke、再释放
glue 持有的内存。

工具元数据使用三个正交维度：

```c
#define CADDONS_TOOL_GROUP_LOCAL  0
#define CADDONS_TOOL_GROUP_NODE   10
#define CADDONS_TOOL_GROUP_MCP    20
```

- `agent_tool_t.group_id` 是应用定义的**生命周期/来源分组**；smart\_home 冻结
  LOCAL/NODE/MCP=0/10/20。
- `agent_tool_t.category_id` 是应用定义的**展示分类**；smart\_home 使用
  UNSPECIFIED/QUERY/CONTROL/SKILL=0/1/2/3，cAGENT core 不解释这些数字。
- `agent_tool_t.flags` 是 core 通用的**可见性与风险属性**，policy 不能从 category 推导风险。
- 动态 glue 必须使用完整 API，同时写入 group 和经过本地映射的 category；远端 category
  只能作为建议，未知值回落为 0。
- `node_` / `mcp_` 前缀用于日志、审计和快速 policy 匹配，但不是唯一安全边界。

本期已在 cAGENT core 增加 `category_id`，但只读自省 API 仍待实现；core 不据
group/category 自动分组或授权。
Settings 页以 core registry snapshot 为工具定义事实源，再合并 addons catalog 的在线状态、
route 和 connection generation。policy 使用自省得到的 group + flags 与精确工具规则；
category 只用于 UI 展示、筛选和排序。详细契约见
`docs/design/cagent-tool-introspection-group-id-design.md`。

### 3.5 Node 工具元数据

OpenClaw 基础 `connect.commands` 可保持兼容；若只得到 command 名，glue 可以先注册空
object schema。为提升 LLM 调用准确率，允许在不破坏旧 Node 的前提下增加可选 metadata：

```json
{
  "commands": ["get_temperature", "set_fan"],
  "toolMeta": [{
    "command": "set_fan",
    "description": "Set bedroom fan power and speed.",
    "inputSchema": {"type": "object", "properties": {}}
  }]
}
```

gateway 对未知 `toolMeta` 忽略；旧 Node 保持可连接，新 Node 才获得精确 schema。

## 四、MCP：设备直连标准 MCP 的受限客户端 Profile

### 4.1 决策、边界与 cAGENT core

任务 C 的 MVP 由 `cagent_addons` 直接作为 **标准 MCP Client** 连接一个受控的 MCP
Server。设备使用 MCP 的 JSON-RPC `initialize`、`notifications/initialized`、
`tools/list` 与 `tools/call`，不再使用 `GET /v1/tools`、`POST /v1/call` 等私有桥接
协议。MCP 的标准数据层是 JSON-RPC；远程 server 使用 Streamable HTTP，stdio 要求 client
启动子进程，不属于 NuttX MVP 范围。

```text
openvela / cAGENT                         标准 MCP Server
------------------                       --------------------------
mcp_client addon  -- Streamable HTTP -->  /mcp
  JSON-RPC initialize                       tools/list / tools/call
  JSON-RPC tools/list                       高德或其他受控服务
  JSON-RPC tools/call
```

这不会修改 `packages/cAGENT/` core：MCP client 是 addon 的 backend；每个发现的 tool
仍通过既有 `remote_tool` catalog、`agent_register_tool()`、policy、guard 与 mutation
queue 注册为普通 `agent_tool_t`。MCP 工具的来源 `group_id` 使用既有 MCP 值，风险映射为
既有 `flags`；cAGENT 不需要知道 MCP、HTTP 或 JSON-RPC。

这不是“实现任意 MCP Server”的承诺。MVP 是一个版本固定、能力受限的标准客户端
Profile；未实现的标准可选能力必须显式拒绝，不能静默降级为私有协议。

### 4.2 MCP Client Profile v1

| 项目 | MVP 支持 | 明确不支持 |
| --- | --- | --- |
| transport | 一个配置固定的 Streamable HTTP endpoint（例如 `/mcp`） | stdio、旧 HTTP+SSE endpoint 自动回退 |
| 生命周期 | `initialize` → `notifications/initialized` → `tools/list` → `tools/call` | server 发起的 sampling、elicitation、roots、logging 请求 |
| 工具 | 显式 allowlist、最多 4 个、同步调用 | Resource、Prompt、Task、工具并行 |
| HTTP body | UTF-8 JSON-RPC；同步 `application/json` 响应 | SSE 流式响应、chunked 无限流 |
| 会话 | 保存 server 返回的 `Mcp-Session-Id`，后续携带；收到 session 404 后重新 initialize | 多 session、长连接 GET notification stream |
| 协议版本 | MVP 固定 `2025-03-26`；初始化协商后在后续请求携带协议版本 header | “始终兼容最新 MCP” |

MVP 协议版本固定为 `2025-03-26`。endpoint 使用配置中的
`http://10.0.2.2:<port>/mcp`（QEMU host）或 `https://<mcp-host>/mcp`（真机 LAN/公网）。
HTTP 只允许 QEMU/受控 LAN 开发；真机访问
第三方 server 必须使用 HTTPS，并校验证书/主机名。MCP URL、协议版本、Bearer token、
allowlist、每工具 timeout 和结果上限均来自管理员配置；LLM、Skill 和用户文本不能改变它们。

`tools/list` 得到的 tool name、description 与 `inputSchema` 是不可信网络输入。addon 必须
限制 JSON 深度、schema/description 长度、工具总数和允许的 schema 子集，然后生成唯一的
`mcp_<server>_<tool>` public name；内部 route identity 使用 `<server-id>:<tool-name>`，
不得让 LLM 提供 URL 或任意 JSON-RPC method。

### 4.3 调用、超时和安全

每个 cAGENT `mcp_*` callback 生成 MCP JSON-RPC `tools/call` 请求，并以本地 monotonic
deadline 限制 connect、send、header 与 body read。deadline 是设备本地时间，**不作为私有
`deadline_ms` 字段发送给 MCP server**；如需关联审计，可在标准 `_meta` 中传入 trace
context。tool result 仅接受受限大小的结构化内容并归一化为 cAGENT result JSON。

- HTTP/JSON-RPC/MCP error 映射为 `not_found`、`unavailable`、`timeout`、`denied`、
  `invalid` 或 `limit`；MCP 失联不影响本地/Node 工具。
- 工具 allowlist 是设备侧第二道边界；高风险控制工具首期默认不导入，即使远端 server
  在 `tools/list` 中发布它们。
- 直连意味着设备保存访问 MCP server 的限权 token。token 只能位于受保护配置，不进入
  trace、工具输出、UI 或日志；不得使用个人高权限 API key。
- 远端 description、result、Resource/Prompt 文本都可能包含 prompt injection；MVP 不导入
  Resource/Prompt，tool description 只作为受限元数据，不可修改 policy 或 system prompt。

### 4.4 sidecar 的后续定位

sidecar 不再是 MVP 前提。仅当目标 server 需要 stdio、OAuth token refresh、SSE/长期通知、
多个协议版本兼容或第三方凭据必须离开设备时，在 host/Raspberry Pi/NAS 部署标准 MCP client
sidecar；它可以向设备提供受控适配接口。引入 sidecar 必须另行版本化，不能改变本节 MVP
的标准 MCP 直连语义。

## 五、tool provider：延后而非删除

全量动态注册在当前 21 工具预算内可行，且能复用 cAGENT 的 schema、disabled、policy 和
事件链；因此 P1-P3 不实现 provider。它不等于永远不需要 provider。

当出现以下任一条件时重新评估：远端工具达到几十个以上、多个 Agent 相互发现、插件
运行时加载，或动态注册/注销频率开始显著影响 schema 和内存。

provider 的方向必须明确：

```text
tool provider：外部动态工具 → cAGENT
tool exporter：cAGENT 本地工具 → 外部 MCP Host
```

MCP server 是 exporter，不是 provider。未来 provider 应采用结构化枚举和按名称精确
分发，不使用“返回堆 JSON + 逐个 provider 试执行”的 ai\_agent 风格；其设计另行评审，
不能反向阻塞当前 Node/MCP glue。

## 六、总体架构

```text
                    Console / LVGL
                           │
                           v
                 smart_home + cAGENT
             9 local tools + dynamic registry
                 │                 │
       node_<id>_<command>     mcp_<server>_<tool>
                 │                 │
           cagent_addons          MCP client callback
                 │                 │
        WS / future transport     MCP Streamable HTTP
                 │                 │
            OpenClaw Node       标准 MCP Server
```

示例：

```text
用户："卧室热不热？热就打开风扇"
  → LLM 调用 node_temp_01_get_temperature
  → gateway 经 WS invoke 到温度 Node，返回 29.5℃
  → LLM 调用 node_fan_01_set_fan {"on":true}
  → gateway 经 WS invoke 到风扇 Node，返回 ok
  → 回复："卧室当前 29.5℃，已打开风扇。"
```

## 七、安全与资源边界

所有本地、Node 和 MCP 工具都必须经过：

```text
LLM tool call
  → cAGENT disabled / 参数大小 / 调用次数限制
  → agent_set_policy_callback()
  → glue 的工具归属、在线和权限检查
  → WS token 或 MCP server 的 TLS / 限权 Bearer 认证
  → 远端执行与结构化结果
```

对 Node 动态工具，`AGENT_TOOL_FLAG_READ_ONLY`、`AGENT_TOOL_FLAG_SIDE_EFFECT` 和
`timeout_ms` 要由 command metadata 或 glue 默认策略填写。MCP 工具默认不应被视为
只读；必须由设备侧 allowlist 明确标注风险。Skill/prompt 只能帮助模型选择，不能替代
这些强制检查。

资源上限至少包括：最大 Node、每 Node 命令数、最大 MCP 工具、工具总数、WS 帧大小、
pending invoke 数、工具 schema buffer、HTTP request/response buffer 与 tool 输出大小。
所有上限通过 Kconfig 或明确编译期宏表达，拒绝超限输入。

## 八、验收矩阵

| 用例               | 预期                                                |
| ---------------- | ------------------------------------------------- |
| Node WS 上线       | `connect` 解析成功，动态注册对应 `node_*` 工具，schema 更新       |
| Node WS 下线       | 工具 mutation 在 agent 空闲时注销；pending invoke 立即失败     |
| 跨 Node 协作        | 温度 Node 查询后控制风扇 Node，LLM 调用链可见                    |
| 动态工具上限           | 21 个工具下 schema 和 HTTP request 不溢出；超限安全拒绝          |
| 单工具禁用            | schema 不包含该工具；旧调用也被 guard/policy 拦截               |
| Node metadata 缺失 | 仍能以兼容空 schema 注册；带 metadata 时模型获得精确 schema        |
| WS 健壮性           | mask、ping/pong、close、超长帧、并发发送和断线唤醒均通过 host 测试     |
| MCP discovery    | 标准 `initialize`/`tools/list` 的 allowlist 工具注册为 `mcp_*`，schema 更新 |
| MCP 调用           | 标准 `tools/call` trace 贯穿设备与 MCP Server；凭据已脱敏              |
| MCP 连接故障       | MCP 返回结构化错误，本地/Node 工具仍可运行                            |

## 九、实施分期

- **P1：WS 协议层 + Node demo**
  - `transport.h`、`ws_transport.c`、`node_proto.c`、`sensor_node`；
  - host 单测和 mock gateway/node；不依赖 cAGENT。
- **P2：gateway glue + 全量 Node 工具注册（任务 B）**
  - mutation queue、remote tool catalog、`node_*` 注册/注销、group\_id、LVGL/Console trace；
  - QEMU/host 双节点演示与容量压力测试。
- **P3：标准 MCP 直连 client（任务 C）**
  - Streamable HTTP Profile、`initialize`/`tools/list`/`tools/call`、`mcp_*`
    发现/注册/调用、认证和故障降级；
  - 保存 MCP JSON-RPC trace 与复赛增量说明。
- **P4：真机与扩展**
  - BOX-3 双机演示、WSS、MQTT/BLE transport 评估；
  - 仅在工具规模触发条件满足时重新评审 provider。

## 十、决策记录

1. WS 是本期 Node 主传输；MQTT/BLE 是解耦后的候选 transport，不是未验证的首期承诺。
2. 本地 9 工具保持细粒度；容量压力优先由远端工具策略解决。
3. 全量远程工具注册当前可行，但依赖 24 工具预算、持久元数据和空闲期 mutation queue。
4. 设备端实现版本固定的标准 MCP Streamable HTTP tools-only Profile；不实现 stdio、OAuth、
   SSE 流或任意 server 的无界兼容。复杂 server 的适配可在后续使用 sidecar。
5. provider 与 MCP exporter 都保留为未来能力，但不得扩大 P1-P3 的实现范围。

## 十一、实施前必须收敛的细节

当前总体方向可实施，但开始写业务代码前需要先固定以下四点。否则 P1 的接口会在
P2/P3 被迫返工。

### 11.1 transport 不能只有 client 语义

§2.2 的 `connect/send/close` 示例只足够表达单连接 client；gateway 需要
`listen/accept` 和多个连接，未来 MQTT 又没有与 socket 一一对应的连接对象。因此实现
接口应使用“逻辑 peer + 连接事件”，至少表达：

```c
typedef struct caddons_transport_peer caddons_transport_peer_t;

typedef enum {
    CADDONS_TRANSPORT_CONNECTED,
    CADDONS_TRANSPORT_MESSAGE,
    CADDONS_TRANSPORT_DISCONNECTED,
    CADDONS_TRANSPORT_ERROR,
} caddons_transport_event_t;

typedef void (*caddons_transport_event_fn)(
    void *user_data,
    caddons_transport_peer_t *peer,
    caddons_transport_event_t event,
    const void *payload,
    size_t payload_len);

typedef struct {
    int  (*start_client)(void *ctx, const char *endpoint);
    int  (*start_server)(void *ctx, const char *endpoint);
    int  (*send)(void *ctx, caddons_transport_peer_t *peer,
                 const void *payload, size_t payload_len);
    void (*close_peer)(void *ctx, caddons_transport_peer_t *peer);
    void (*stop)(void *ctx);
} caddons_transport_ops_t;
```

实现时必须把 §2.2 已冻结的契约逐字写入头文件注释：每 peer reader、per-peer 发送锁、
callback payload 借用生命周期、callback 禁止阻塞，以及 `stop()` join 所有内部线程。
WS transport 把一个 TCP/WS 连接映射为一个 peer；未来 MQTT transport 可把
`node_id`/topic 映射成逻辑 peer。`peer` 仅在 CONNECTED 至 DISCONNECTED callback 返回前
有效，上层跨过该边界只能保存自己的 `route_id`/`connection_gen`，不能保存悬空 peer 指针。

### 11.2 21 个工具预算需要全局上限

现有 `CAGENT_ADDONS_MAX_NODE_COMMANDS=8` 是**每节点**上限，而
`CAGENT_ADDONS_MAX_NODES=4` 允许理论上发现 32 个 Node command；这与“最多 8 个 Node
工具”的预算不一致。实现前增加全局容量，并同时保留每来源上限：

```text
CAGENT_ADDONS_MAX_NODE_TOOLS=8       # 所有 Node 合计
CAGENT_ADDONS_MAX_MCP_TOOLS=4        # 所有 MCP server 合计
CAGENT_ADDONS_MAX_REMOTE_TOOLS=12    # 最终兜底
CAGENT_ADDONS_MAX_TOOL_NAME=64
CAGENT_ADDONS_MAX_TOOL_DESCRIPTION=256
CAGENT_ADDONS_MAX_TOOL_SCHEMA=1024
```

`public_name` 的 64 字符限制包含 `node_`/`mcp_` 前缀和所有分隔符；先完整拼接再校验，
超长直接拒绝，不能截断。达到上限时按显式 allowlist/优先级选择工具，不能依赖节点连接
先后顺序，也不能注册一半后静默丢弃。

演示期 allowlist 和优先级使用 `/data/cagent_addons.json` 运行时配置；Kconfig 只提供无凭据
的默认路径、端口和可选编译期 fallback。多个符合 allowlist 的工具仍超过配额时，先按
priority 降序、再按 `route_id` 字典序选取；同一 catalog 输入必须产生同一注册结果，并为
每个未注册工具输出明确的结构化原因和脱敏日志。

两套 smart\_home defconfig 必须显式设置 `CONFIG_CAGENT_MAX_TOOLS=24`，并使用
真实 schema 验证 8KB tool schema buffer 和 12KB OpenAI request buffer；“21 < 24”只证明
槽位数量，不证明 HTTP 请求一定容纳得下。

### 11.3 网络超时必须由 addon 真正执行

cAGENT 当前的 `agent_tool_t.timeout_ms` 在 execute callback 返回后才检查耗时，不能中断
阻塞中的 socket、HTTP 或条件变量等待。因此：

- Node callback 必须用 monotonic deadline 驱动 pending wait；超时后从 pending 表摘除，
  晚到 result 只记录并丢弃；节点断线应立即唤醒对应 pending。
- MCP HTTP 必须给 connect/send/recv 全部设置剩余 deadline；取消或超时通过
  `shutdown()`/close 打断阻塞 I/O。
- addon 的实际超时要小于 `agent_tool_t.timeout_ms`，后者只作为第二道检测和统计。
- 所有等待使用 monotonic clock；不要用会被校时影响的 wall clock 计算 deadline。

### 11.4 工具身份与 schema 必须稳定

`node_id`/command 清洗后可能碰撞，例如两个不同原名都变成 `temp_01`。glue 必须同时保存：

```text
route_id       内部稳定身份，不暴露给 LLM
source_name    远端原始名称，用于实际 invoke
public_name    node_<id>_<command> / mcp_<server>_<tool>
connection_gen 防止旧连接的 disconnect 删除重连后的同名节点
```

`public_name` 必须校验字符集、长度和全 registry 唯一性；发生清洗碰撞时拒绝并记录原因，
不要自动覆盖。远端 description/schema 是不可信输入，需要限制长度、JSON 深度、property
数量和允许的 schema 子集。Node 协议可兼容缺失 metadata 的旧节点，但本项目的
`sensor_node` 演示命令必须携带精确 schema，否则 `set_fan(on, speed)` 等带参数工具的
模型调用准确率无法保证。

MCP Client Profile 的实现字段以 §4.2 和 `mcp-extension-plan.md` 为准：

```text
POST <configured /mcp endpoint>
  JSON-RPC initialize
  → serverInfo, capabilities, protocolVersion, optional Mcp-Session-Id

POST <configured /mcp endpoint>
  JSON-RPC notifications/initialized
  JSON-RPC tools/list
  JSON-RPC tools/call {name, arguments}
```

MCP server 的原始 tool name 只用于标准 `tools/call`；设备以 `<server-id>:<tool-name>`
作为内部 route identity，并将清洗后的 `mcp_<server>_<tool>` 注册给 cAGENT，从而避免名称
冲突。每个请求都必须有 JSON-RPC id、`Content-Type: application/json`、协商后的协议版本
header；若 server 返回 session id，后续请求携带该 header。MVP 仅接受有界、同步的 JSON
body；SSE、chunked 无限流和 server→client request 返回明确的不支持错误。

## 十二、实施步骤与文件修改清单

### 12.1 实施顺序

整个方案分为 **7 个步骤**。顺序是依赖关系，不建议同时铺开 Node、glue 和 MCP 三条链路。

| 步骤                              | 主要工作                                                           | 完成标志                                                           |
| ------------------------------- | -------------------------------------------------------------- | -------------------------------------------------------------- |
| 0. 冻结 contract 与资源表             | 固定 transport ownership、OpenClaw 帧、MCP Client Profile、命名、错误码和所有 Kconfig 上限 | 头文件可审查；协议 golden JSON 固定；不含 TODO 语义                            |
| 1. 实现 WS/Node 纯协议层              | WS upgrade/framing、OpenClaw evt/req/res codec、完整消息重组、非法输入拒绝    | host gcc 单测通过；协议层不链接 cAGENT/NuttX                              |
| 2. 实现 Node client 与 sensor demo | 重连、challenge/connect、命令表、invoke/result、精确 tool metadata        | golden frames 与官方语义 Python mock gateway 主验收通过             |
| 3. 实现 gateway、pending 与动态 glue  | 多 peer、鉴权、节点 catalog、pending deadline、全量注册/注销、结果归一化            | cAGENT 能调用两个 Node 的工具；掉线立即失败且无悬空指针                             |
| 4. 接入 smart\_home 与 UI          | 串行 mutation queue、启动/停止、配置、group\_id、远程工具/节点状态与 trace 展示       | QEMU 中 9 本地 + Node 工具共存；Agent 运行中上下线不破坏 registry               |
| 5. 实现标准 MCP 直连 client            | Streamable HTTP Profile、allowlist、发现/刷新、`mcp_*` 注册和调用               | `initialize`/`tools/list`/`tools/call` trace 可证明真实 MCP；连接故障不影响本地/Node |
| 6. 资源、故障与真机验收                   | 容量压力、断线/超时/重连、协议互通、BOX-3、文档和演示证据                               | 验收矩阵全部通过；构建/运行步骤可由他人复现                                         |

### 12.2 步骤 0：冻结接口、上限和测试样本

先修改公共头文件和 Kconfig，不写网络线程：

1. 新建 transport/WS 内部接口，把 §2.2 的每 peer reader、callback 禁止阻塞、借用 payload
   和 `stop()` join 语义写入契约测试。
2. 在 `node_proto.h` 中定义有上限的结构体和 encode/decode API；未知字段允许忽略，未知
   protocol version 必须拒绝。
3. 在 Node command metadata 中加入 description、input schema、risk、timeout；旧节点只发
   commands 时走兼容默认值。
4. 固定 Node/MCP 错误码到 cAGENT error 的映射；网络线程不直接返回随意文本。
5. 增加全局 Node/MCP/remote 工具上限、名称/schema/result 长度上限。
6. 冻结 Node `18790`/WS `/`/protocol 3 和 MCP `18800`、QEMU `10.0.2.2` 默认值；运行时
   endpoint/allowlist 使用 `/data/cagent_addons.json`，不把 token 写进默认配置。
7. 保存来自 `packages/ai_agent` 的握手与 invoke golden frames，后续用例只对照样本，
   不在实现过程中反复猜协议。

注意：参考 `ai_agent` 发出的 `connect.challenge.nonce` 当前没有参与 token 计算。为保持
互通，本期仍使用 `connect.params.auth.token`；它在 plain WS 上不能防窃听或重放，所以
只能用于隔离 LAN 演示。若增加 nonce-HMAC，必须作为双方都声明支持的扩展，不能悄悄改变
官方兼容路径。

### 12.3 步骤 1：WS 和 OpenClaw 协议层

实现顺序为：TCP 分包读取 → HTTP Upgrade → WS frame → 完整 text message → OpenClaw
JSON codec。即使 P1 不支持 fragmented WebSocket message，也必须支持一个 frame 被多次
`recv()` 才收全；不能假设一次 socket read 等于一帧。

WS 最小实现还必须校验 `Sec-WebSocket-Accept`、RSV/opcode、mask 方向、control frame
长度和最大 payload，处理 partial send，并给协议错误发送合适 close。ping/pong 可以在
收包线程处理，但应用层 text callback 不得在持有 socket/节点表锁时执行。

完成后先跑纯 host 测试，再进入 NuttX。此步骤不注册任何 cAGENT 工具。

### 12.4 步骤 2：Node client 与演示节点

Node client 只维护一个 gateway 连接，使用带 jitter 的有界指数退避；收到 challenge 后
发送 protocol 3 的 connect。命令 handler 不在 WS 接收锁中执行，避免慢设备动作阻塞
ping/pong；首期可使用一个受限 worker queue 串行执行。

新增 `sensor_node` 最少提供：

- `get_temperature`：只读、无参数、返回结构化温度；
- `set_fan`：副作用工具，schema 明确 `on` 和可选 `speed`；
- 可选故障开关：延时、返回错误或主动断线，用于验收 timeout/recovery。

主验收门是两部分：回放从 `ai_agent` 源码提取的 golden frames；连接一个按官方 protocol 3
语义实现的 host Python mock gateway。这样可以防止自有 client/gateway 互相“错误兼容”，
又不要求 P2 前先构建完整 `ai_agent` 应用。与真实 `ai_agent` 的互通保留到 P4 作为
best-effort 加分验证，不作为 P1/P2 阻塞条件。

### 12.5 步骤 3：gateway 与远程工具 glue

gateway 为每个连接分配逻辑 peer 和 `connection_gen`。同一 node id 重连时先原子切换到新
generation；旧 fd 随后的 disconnect 不得删除新连接或注销它的工具。

glue catalog 采用至少以下状态：

```text
DISCOVERED → REGISTER_QUEUED → REGISTERED
REGISTERED → DISABLE_QUEUED → DRAINING → REMOVED
```

网络线程只更新 catalog、在线状态和 pending，不直接修改 cAGENT registry。执行 callback
进入时增加 inflight 引用，退出时减少；注销先阻止新调用并等待 inflight 清零，最后才能
释放浅拷贝指向的 name/description/schema/context。

cAGENT 当前不提供独立的 registry 锁，因此 mutation 和 `agent_run()` 必须由同一个
smart\_home agent worker 串行调度。节点在 run 中掉线时，已注册 callback 通过 catalog
online/generation 检查返回 `node_offline`；真正 unregister 等本次 run 结束后执行。

该状态机不必等到 NuttX：使用 cAGENT standalone CMake 构建出的真实静态库和 mock model，
在 host 测试中覆盖 register/unregister、mutation 顺序、inflight drain、重复重连和浅拷贝
生命周期。协议测试可以 mock transport，但 registry/guard/schema 必须使用真实 cAGENT。

### 12.6 步骤 4：smart\_home 集成

在 smart\_home 中新增一个很薄的 addons adapter，负责：

1. 读取非敏感 endpoint/port 和运行时 token 配置；
2. 创建 gateway/MCP 实例，并把 mutation 投递给 agent worker；
3. 把 Node、远程工具和结构化 trace 转换为 Console/LVGL 可消费的 view model；
4. 按应用退出顺序先停止新调用，再停止网络线程，最后注销工具和销毁 agent。

现有 9 个本地工具保持当前颗粒度、名称、handler 和 schema；`group_id=0` 表示 LOCAL。为了
让 core 自省直接返回展示分类，注册入口改用完整 `agent_tool_t` 或 smart\_home 内部 helper，
显式填写 `category_id`，不合并工具。Settings 页使用 core snapshot 合并 addons catalog，
但 policy 仍按精确 tool name、group 和 flags 判断，不能依赖 category 或名称前缀授权。

### 12.7 步骤 5：标准 MCP 直连 client

先用 fake **标准 Streamable HTTP MCP Server** 固定 `initialize`、
`notifications/initialized`、`tools/list` 与 `tools/call` 的 JSON-RPC fixture，再接高德等
真实 MCP Server。fake server 必须使用与 MVP 相同的有日期协议版本、endpoint、header 和
同步 JSON 响应，不能用私有 `/v1/*` RPC 替代。

设备端 `mcp_client` 使用同步、有 deadline 的有界 HTTP/1.1 client，完成协议版本协商、
可选 session id 保存、JSON-RPC id 匹配及 header/body 上限校验。发现结果仍通过步骤 3 的
mutation queue 注册；refresh 采用 catalog diff，不先清空全部工具。对于可能有副作用的
MCP tool，网络失败后默认不自动重试。SSE、OAuth 或 stdio server 的接入不阻塞 MVP，留待
后续 sidecar 适配。

### 12.8 步骤 6：最终验收与交付

除 §8 的矩阵外，必须新增：

- golden frames + 官方语义 Python mock gateway 双向互通为必测；真实 `ai_agent` gateway/node
  双向互通为 P4 best-effort 加分项，失败不阻塞任务 B/C 主交付；
- 名称清洗碰撞、重复 node id 重连、旧连接迟到 disconnect；
- Agent 正在调用工具时节点下线、result 超时后迟到、停止过程中仍有 pending；
- 4 个 Node × 每个 8 commands 的发现压力，验证最终只按 allowlist 注册总计 8 个；
- 真实 21 工具 schema/request 大小记录，以及 QEMU/BOX-3 栈和 heap 峰值；
- MCP 假服务的超长 header/body、错误 JSON、错误 version、401、超时和重复 request id；
- 日志扫描，确保 Node token、MCP/LLM/API key 没有进入日志和比赛截图。

### 12.9 文件修改统计

下面是按当前目录骨架预计的文件范围。“新增”文件名可在编码时小幅调整，但职责边界不要
重新混入 `smart_home_tools.c` 或 cAGENT core。

| 状态 | 文件/目录                                                         | 修改内容                                               |
| -- | ------------------------------------------------------------- | -------------------------------------------------- |
| 修改 | `packages/cagent_addons/Kconfig`                              | 增加 transport、安全配置和全局 Node/MCP/remote 工具及元数据容量上限    |
| 修改 | `packages/cagent_addons/CMakeLists.txt`                       | 纳入 transport、gateway/glue、host test 源文件及编译宏        |
| 修改 | `packages/cagent_addons/Makefile`                             | 与 CMake 保持相同源文件和 Kconfig 宏映射                       |
| 修改 | `packages/cagent_addons/README.md`                            | 状态、构建、配置、互通测试和限制说明改为 rev2                          |
| 新增 | `packages/cagent_addons/include/cagent_addons/transport.h`    | peer/event/ownership 抽象                            |
| 新增 | `packages/cagent_addons/include/cagent_addons/ws_frame.h`     | WS 帧解析器、writer 和错误接口                               |
| 修改 | `packages/cagent_addons/include/cagent_addons/node_proto.h`   | OpenClaw 有界结构体、metadata、codec API                  |
| 修改 | `packages/cagent_addons/include/cagent_addons/node_client.h`  | client config、command metadata、start/stop API      |
| 修改 | `packages/cagent_addons/include/cagent_addons/node_gateway.h` | gateway config、catalog/list、lifecycle API          |
| 新增 | `packages/cagent_addons/include/cagent_addons/remote_tool.h`  | glue catalog、backend execute、mutation 接口           |
| 修改 | `packages/cagent_addons/include/cagent_addons/mcp_bridge.h`   | 标准 MCP endpoint、版本、认证、catalog/lifecycle API |
| 新增 | `packages/cagent_addons/src/transport/ws_transport.c`         | TCP/WS client/server、peer、多连接和真正 I/O deadline      |
| 修改 | `packages/cagent_addons/src/node/ws_frame.c`                  | RFC 6455 最小子集实现                                    |
| 修改 | `packages/cagent_addons/src/node/node_proto.c`                | evt/req/res、connect、invoke/result codec 与校验        |
| 修改 | `packages/cagent_addons/src/node/node_client.c`               | 握手、重连、keepalive、command worker、结果回送                |
| 修改 | `packages/cagent_addons/src/node/node_gateway.c`              | listen/peer、鉴权、generation、节点表和 pending 表           |
| 修改 | `packages/cagent_addons/src/glue/remote_tool.c`               | 动态注册、引用生命周期、命名、配额、路由和结果归一化                         |
| 修改 | `packages/cagent_addons/src/mcp/mcp_bridge.c`                 | Streamable HTTP、JSON-RPC lifecycle、catalog diff、MCP callback |
| 新增 | `packages/cagent_addons/tests/CMakeLists.txt`                 | 注册 host 单元测试                                       |
| 新增 | `packages/cagent_addons/tests/test_ws_frame.c`                | WS 分包、mask、控制帧、超长帧和 partial I/O 测试                 |
| 新增 | `packages/cagent_addons/tests/test_node_proto.c`              | golden frame、未知字段、非法 JSON/版本测试                     |
| 新增 | `packages/cagent_addons/tests/test_node_lifecycle.c`          | 重连 generation、pending/timeout/late result 测试       |
| 新增 | `packages/cagent_addons/tests/test_remote_tool_lifecycle.c`   | 真实 cAGENT 静态库 + mock model 测试 catalog/mutation/inflight/浅拷贝生命周期 |
| 新增 | `demos/sensor_node/`                                          | 无 cAGENT 的温度/风扇 Node 演示及构建/Kconfig 文件              |
| 新增 | `demos/smart_home/src/agent/smart_home_addons.c`              | addons 初始化、mutation queue、事件/view model 适配         |
| 新增 | `demos/smart_home/src/agent/smart_home_addons.h`              | smart\_home 内部 addons API                          |
| 新增 | `demos/smart_home/src/config/smart_home_addons_config.c`、`.h` | 解析 `/data/cagent_addons.json`，校验 endpoint/allowlist/priority，持有运行时配置 |
| 新增 | `demos/smart_home/res/config/cagent_addons.example.json`      | 无 token/第三方凭据的设备端配置模板 |
| 修改 | `demos/smart_home/src/agent/smart_home_agent.c`               | 在 agent worker 中串行处理 run 与 registry mutation       |
| 修改 | `demos/smart_home/src/agent/smart_home_agent.h`               | addons lifecycle/状态查询接口                            |
| 修改 | `demos/smart_home/src/ui/smart_home_ui.c`                     | Console 节点、工具、trace 与刷新命令                          |
| 修改 | `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c`     | 合并本地/Node/MCP 工具开关和来源分组                            |
| 修改 | `demos/smart_home/src/ui/lvgl/smart_home_lvgl_panel.c`        | 节点在线状态与跨设备执行摘要                                     |
| 修改 | `demos/smart_home/CMakeLists.txt`、`Makefile`                  | 编入 smart\_home addons adapter，声明 cagent\_addons 依赖 |
| 修改 | `demos/smart_home/Kconfig`                                    | gateway/MCP endpoint、协议版本、认证与运行时配置文件路径          |
| 修改 | `board/goldfish-arm64/configs/smart_home/defconfig`           | 开启 gateway/MCP，设置 24 tools 和 buffer 上限             |
| 修改 | `board/esp32s3-box-3/configs/smart_home/defconfig`            | 真机对应选项、网络栈、线程与容量配置                                 |
| 新增 | `board/goldfish-arm64/configs/sensor_node/defconfig`          | QEMU Node 角色最小配置；真机节点配置在 P4 再增加                    |
| 新增 | `tests/integration/mock_openclaw_gateway.py`                  | 按官方 protocol 3/golden frames 实现的主机主验收 gateway |
| 新增 | `tests/integration/mock_mcp_server.py`                         | MVP Profile 的标准 MCP fake server 与 JSON-RPC trace   |
| 新增 | `tests/integration/` 其余文件                                  | 双节点协作、MCP 故障注入及 P4 官方互通脚本 |
| 修改 | `docs/plans/mcp-extension-plan.md`                                  | 与本文直连 Profile、认证边界和名称规则对齐                     |
| 修改 | `docs/HANDOVER.md`                                            | 删除 MQTT-first/本地工具聚合等已被 rev2 替换的旧结论                |
| 修改 | `docs/design/cagent-addons-design.md`                                | 页首标记 v1 已被 rev2 替代，避免继续作为实现依据                      |

本期原则上**不修改** `packages/cAGENT/src/` 和 `packages/cAGENT/include/`：动态工具通过现有
public API 接入，registry 并发由 smart\_home 单一 worker 串行化，真实网络超时由 addon
执行。若后续要把 registry 锁或可中断工具执行提升为通用 core 能力，应单独设计和测试，
不能与任务 B/C 实现混在同一阶段。

## 十三、实施状态

### 13.1 2026-08-05：步骤 0 完成，步骤 1 首批完成

本轮已经落地：

- 新增稳定的 addon 错误码、全部资源上限与 Node/MCP 默认端点常量；
- 冻结 `transport.h` 的 peer/event、reader-thread callback、借用 payload、per-peer send
  串行和 `stop()` join 契约；
- 冻结 Node client、gateway、remote catalog/mutation 与 MCP bridge 公共 API；
- 实现 RFC 6455 最小 WS 子集：HTTP Upgrade、`Sec-WebSocket-Accept` 校验、client mask、
  text/close/ping/pong、有界分包重组、mask 方向与控制帧校验；
- 实现 OpenClaw protocol 3 的 `evt/req/res` codec、connect 解析/编码、旧 `commands`
  兼容、`toolMeta` 精确 metadata、版本拒绝和 public name 无截断校验；
- 保存 challenge/connect/hello-ok/invoke/result golden JSON，并增加 host 单元测试；
- 主机 Debug `-Wall -Wextra -Werror` 与 Address/Undefined sanitizer 测试均通过。

尚未完成、不得误标为可用：

- `ws_transport.c` 的 socket、deadline、线程 start/stop；
- Node client worker、mock gateway 与 `sensor_node`；
- gateway pending、remote catalog 实现、cAGENT registry mutation；
- smart\_home、MCP client/bridge 和两套板级 defconfig 接入。

因此当前可以独立构建和测试**纯 WS/Node codec**，但还不能启动 Node 网络链路，也没有向
cAGENT 注册远程工具。下一批从 `ws_transport.c` 和 Node client 状态机继续，不能跳过
mock gateway 验收直接接 glue。

### 13.2 2026-08-05：P2 gateway/glue 核心完成

本轮完成了不依赖真实 socket 的 P2 核心，并用 mock transport + 真实 cAGENT 静态库验证：

- `transport.h` 增加 transport 分配的 `peer_generation`，gateway 用
  `(peer, peer_generation)` 识别连接实例，避免 peer 槽位复用后旧 disconnect 误删新连接；
- gateway 实现共享 token 鉴权、Node 元数据/catalog、同名节点重连替换、每连接
  `connection_gen`、pending invoke、单调时钟 deadline、超时失败和迟到 result 丢弃；
- transport reader 回调只做有界解析和状态更新；challenge/hello/error 由独立控制发送
  worker 发送，远程工具执行由 agent worker 发起，不阻塞 reader；
- remote catalog 实现 Node/MCP/总量配额、public name 冲突拒绝、descriptor 深拷贝、
  register/unregister mutation、enable/disable、inflight 引用排空及重连替换；
- 动态注册使用完整 `agent_tool_t`，Node/MCP 的 `group_id` 分别为 10/20；core 字段和本地
  工具 category 已实现，远程 category 仍待按工具自省设计补齐，并且只接受本地映射后的展示
  分类；远程结果统一为
  `{ok, source, content}` 或结构化 error，且真实传入模型消息；
- gateway stop 会终止 pending、将节点置为离线并排队注销工具。应用必须在销毁
  gateway/catalog 前由单一 agent worker 应用全部 unregister mutation 并等待调用排空；
- 新增 host 测试覆盖正确/错误 token、重连代际、旧连接迟到 disconnect、真实
  `agent_run()` 远程调用、硬超时、迟到 result、执行中下线的延迟注销以及 stop 清理。

本节所称“P2 核心完成”不等于任务 B 端到端完成。以下依赖仍未落地：

- `ws_transport.c` 的 TCP/HTTP Upgrade、peer reader、send 串行、I/O deadline 和 stop/join；
- Node client worker、官方语义 mock gateway、`demos/sensor_node`；
- smart_home adapter 的初始化、mutation 消费、配置、UI/view model 接入；
- QEMU/BOX-3 网络、栈与 heap 实测。

因此下一步先补齐 P1 的真实 WS transport 和 Node client，再把已经验证的 P2 核心接入
smart_home；不得把当前 mock transport 测试结果描述成 OpenClaw 网络互通完成。

### 13.3 2026-08-05：真实 WS transport 与 Node client 完成

本轮补齐了 P2 核心依赖的真实网络路径：

- 新增 `ws_transport.h/.c`，实现 `ws://` endpoint 解析、非阻塞 TCP connect/listen、
  client/server HTTP Upgrade、每 peer reader、每 peer send mutex 和 partial send/recv；
- 接收路径复用步骤 1 的有界 parser，只接受单帧 text/ping/pong/close，按角色强制校验
  mask；协议错误和超长帧发送相应 close code 后断开，不按远端长度分配内存；
- `stop()` 先关闭 listener、shutdown 正在 Upgrade/读取的 peer，再 join accept 和所有
  reader；返回后不再产生 callback。peer 槽位复用会分配更大的 `peer_generation`；
- transport ops 增加可选 `keepalive()`，WS 映射为 ping；未来 MQTT 可以映射为其原生
  keepalive，而 Node client 不需要依赖 WS 私有类型；
- Node client 实现完整状态机、共享 token、protocol 3 connect、精确 `toolMeta`、响应 id
  关联、受限命令队列和独立 command worker；设备动作不在 transport reader 中执行；
- 断线后使用带 jitter 的有界指数退避重连，连接期间按配置发送 transport keepalive；
  metadata 和配置字符串由 client 深拷贝，handler/user_data 生命周期由调用方持有；
- 新增真实 localhost 测试，覆盖双向 WS 文本、mask、ping/pong、close、重连 generation，
  以及 Node client → gateway → remote catalog → 真实 cAGENT → Node handler → result 的
  完整调用；gateway 重启后工具会注销，client 自动重连并重新注册后可再次调用；
- host `-Wall -Wextra -Werror` 和 Address/Undefined sanitizer 的 6 组测试全部通过；
  以 host libc 进入 `__NuttX__` 条件分支的独立编译也通过。

仍未完成的步骤 2/任务 B 应用层内容：

- `demos/sensor_node` 及其 QEMU defconfig；
- 按官方语义独立实现的 Python mock gateway 验收（当前端到端测试使用本项目 gateway）；
- smart_home adapter、运行时配置、UI/view model 与板级资源实测；
- `wss://` 不在本期范围，当前 plain WS 仍仅允许可信 LAN + 非空共享 token。

因此当前可称为“**库级 Node 网络链路完成**”，不能称为“任务 B 应用交付完成”。下一批先
落地 `sensor_node` 和独立 mock gateway，再进入 smart_home 步骤 4。

### 13.4 2026-08-05：sensor_node 与 Goldfish 最小配置完成

本轮完成步骤 2 的 openvela Node 角色应用：

- 新增 `demos/sensor_node`，只依赖 `cagent_addons` Node client，不依赖 cAGENT、LLM、
  LVGL 或 MCP；提供 CMake/Make/Kconfig 接入及独立运行说明；
- 运行时从 `/data/sensor_node.json`（或命令行指定路径）读取 version 1 配置，严格校验
  `ws://` endpoint、非空共享 token、node id、profile、模拟温度和故障参数；token 不进入
  defconfig、不打印到日志，client 创建后立即清除应用侧副本；
- `temperature`、`fan`、`combined` 三种 profile 分别发布 `get_temperature`、`set_fan`
  或二者；命令 metadata 带精确 JSON Schema、read-only/side-effect risk 和 2 s/3 s
  timeout；handler 还会做参数白名单校验，不能只依赖 LLM 生成正确参数；
- 故障注入支持 `delay` 和 `error`。主动断线由停止 Node、停止 gateway 或断网完成，不在
  command worker 内调用 client stop，避免线程自 join；
- 新增 `board/goldfish-arm64/configs/sensor_node/defconfig`，只保留 Goldfish 启动、NSH、
  文件系统、VirtIO 网络、TCP/UDP/DNS、随机源、cJSON、工作队列和 Node client 的最小
  依赖闭包；生成配置确认 `CONFIG_CAGENT`、`CONFIG_SMART_HOME_DEMO`、
  `CONFIG_GRAPHICS_LVGL` 均未启用；
- 增加 `cjson_compat.h`，解决 host 上游头路径 `cJSON.h` 与 openvela 导出路径
  `netutils/cJSON.h` 的差异，Node client/gateway/glue 共用同一入口；
- host 端 6 组协议/gateway/端到端回归全部通过；Goldfish CMake 固件在 `-Werror` 下完成
  1561 个目标的编译与最终链接，产出 `vela_ap.elf`/`vela_ap.bin`，并确认包含
  `sensor_node_main`、Node client 和 WS transport 符号。

步骤 2 尚有一个独立验收项：按官方 protocol 3 语义编写 Python mock gateway，并用它
验证 challenge/connect/invoke 的 golden-frame 兼容性。当前真实 socket 端到端测试使用
本项目 gateway，能证明实现闭环，但不能替代“第三方语义基准”验收。该项完成后再进入
smart_home adapter（步骤 4），避免两个新端点仅对彼此兼容。

### 13.5 2026-08-05：sensor_node 内部架构重构完成

在不改变配置 v1、profile、工具名称、schema、返回 JSON 和 OpenClaw 线协议的前提下，
`sensor_node_main.c` 已从单文件实现拆成五个职责边界：

- `sensor_node_main.c` 只处理命令行、退出信号和进程生命周期；
- `sensor_node_app.c` 负责配置、模拟设备、工具集、WS transport 与 Node client 的装配和
  逆序释放，应用对象改为堆分配，避免把全部状态压在 main 线程栈上；
- `sensor_node_config.c` 独立负责有版本的 JSON 配置读取与校验，并公开纯内存 parse API，
  使配置边界无需启动 NuttX 或网络即可测试；
- `sensor_node_device.c` 使用类型化的设备状态、风速和故障目标，后续接真实驱动时不需要
  修改 JSON/OpenClaw 适配；当前命令由 Node client 串行执行，因此暂不引入互斥锁；
- `sensor_node_tools.c` 只负责精确 metadata/schema、参数白名单和设备 API 适配，命令模板
  静态初始化，消除运行时拼装 metadata 时忽略字符串复制错误的风险。

新增独立 host 测试覆盖配置默认值与错误边界、三种 profile、metadata、温度/风扇调用、
非法参数和故障传播；2 组 sensor_node 测试与 6 组 cagent_addons 回归全部通过。Goldfish
配置完成增量重编译与最终链接，五个拆分后的源文件均进入固件。这个重构不改变步骤 2
仍待完成的独立 Python mock gateway 验收项。
