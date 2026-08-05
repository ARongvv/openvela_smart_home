# cAGENT MCP 协议扩展方案

> 状态：2026-08-05，与 `cagent-addons-design-rev2.md` 对齐。
> P1-P3 只实现“外部 MCP 工具 → sidecar → cAGENT”的工具导入方向；
> MCP exporter/server 是未来能力，不修改 cAGENT core，也不阻塞任务 C。

## 1. 目标与架构决策

本方案定义 MCP（Model Context Protocol）与 `cagent_addons`/smart\_home 的扩展边界。
当前目标是让 cAGENT 调用外部 MCP 能力；未来如有明确需求，再由 host gateway 向外部
AI Host 暴露受控的家庭工具。

**架构决策：完整 MCP 协议优先部署在家庭网关或 sidecar；cAGENT 端只接入稳定、受限的桥接接口。**

理由：MCP 包含 JSON-RPC 生命周期、能力协商、工具发现、HTTP transport、认证与协议演进。将这些长期变化的能力全部放入 ESP32/NuttX 固件会增大 Flash/RAM、攻击面和维护成本。cAGENT 的核心定位仍然是受限 ReAct loop、工具、Skill、session 和 runtime 抽象。

```text
 +------------------+    fixed HTTP RPC v1    +------------------------+
 | cAGENT/smart_home| ----------------------> | MCP Gateway / Sidecar  |
 | mcp_bridge       |  GET tools / POST call  | standard MCP client    |
 +--------+---------+                         +-----------+------------+
          |                                               |
          | local/Node tools                              | Streamable HTTP/stdio
          v                                               v
   device_service                                external MCP servers
```

MCP 是 Agent 的上下文与工具交换协议，不是设备实时总线。设备控制继续使用 `device_service`、Matter、MQTT 或本地 RPC；MCP Gateway 只将这些能力包装为可发现、可调用、受授权的工具和资源。

## 2. 范围

### 2.1 支持的目标

1. cAGENT 通过 sidecar 调用 allowlist 后的外部 MCP 工具。
2. 将每个外部工具全量动态注册为 `mcp_<server>_<tool>`，最多 4 个。
3. 对每个 MCP server、tool 和调用建立明确的权限、超时、大小限制和审计。
4. 保存标准 MCP `initialize/tools/list/tools/call` trace，作为比赛任务 C 的证据。

### 2.2 不在第一阶段实现

1. 在 MCU 上启动任意外部子进程，因此不支持 MCU 端 stdio MCP client。
2. 将任意远程 MCP tool 无筛选地注册给 LLM。
3. MCP server 直接暴露到公网。
4. 由 MCP server 反向要求 cAGENT 进行模型采样、用户输入或文件系统访问。
5. 将 MCP 协议对象作为 cAGENT 核心 public API 的必选依赖。
6. 在 P1-P3 实现 MCP exporter/server、Resource 或 Prompt 对外暴露。

## 3. MCP 与 cAGENT 的对象映射

| MCP primitive           | cAGENT / smart\_home 映射                 | 处理原则                       |
| ----------------------- | --------------------------------------- | -------------------------- |
| Tool                    | `agent_tool_t`                          | 仅允许显式批准的工具；参数 schema 在网关校验 |
| Resource                | context provider 或按需 `read_resource` 工具 | 默认摘要化，避免压垮 context buffer  |
| Prompt                  | smart\_home Skill 或受控 prompt 模板         | 视为不可信外部文本，不能授予执行权限         |
| Progress / notification | cAGENT event callback                   | 入队到 UI/应用 worker，回调不可阻塞    |
| MCP auth                | Gateway 的身份和 token 管理                   | MCU 不保存第三方长效 token         |

MCP Tool 结果要转换为 cAGENT 约定的 UTF-8 JSON：

```json
{
  "ok": true,
  "source": "mcp:home-gateway",
  "request_id": "...",
  "content": {"reported_state": {"on": true}}
}
```

失败结果必须保留可机读错误类别，而不能只返回字符串：

```json
{
  "ok": false,
  "error": {
    "code": "permission_denied",
    "retryable": false,
    "message": "Tool is not granted for this home."
  }
}
```

## 4. 实现方案对比

### 4.1 方案 A：cAGENT 原生 MCP Client

cAGENT 直接实现 JSON-RPC、MCP 初始化、`tools/list`、`tools/call`，并用 HTTP transport 访问远端 MCP server。

优点：链路短，不依赖额外网关进程。缺点：协议版本、HTTP 流式能力、OAuth、工具缓存和动态变化都需要嵌入式实现及长期维护。仅适合后续资源充足的 Linux/NuttX 网关 profile，不适合当前 ESP32-S3 demo 的首期。

### 4.2 方案 B：cAGENT 原生 MCP Server

在设备或网关上把 smart\_home 工具直接映射为 MCP `tools/list` 与 `tools/call`。

优点：可被桌面 AI Host、调试工具或自动化平台发现。缺点：需要完整入站认证、Origin 校验、限流和网络暴露治理。首期仅建议在 localhost 或受控局域网网关运行。

### 4.3 方案 C：MCP Gateway / Sidecar（推荐）

网关运行完整 MCP SDK。它面向外部是 MCP Client/Server，面向 cAGENT 是固定版本、最小化的本地 RPC 或 MQTT 接口。

优点：把可变协议和 OAuth 留在易升级的 Linux 环境；cAGENT 保持轻量；可统一审计和策略。缺点：需要维护一个网关服务。

本项目 P1-P3 只采用方案 C。方案 B 是未来 exporter 能力，必须单独评审认证、Origin、
限流和 cAGENT 安全执行 API，不能反向扩大任务 C。

## 5. Gateway 设计

### 5.1 配置清单

每个 MCP server 必须显式配置，不允许模型提供 URL：

```yaml
servers:
  - id: home-gateway
    transport: streamable_http
    endpoint: https://gateway.example.invalid/mcp
    enabled: true
    allowed_tools:
      - home.get_status
      - home.set_light
      - home.run_scene
    max_result_bytes: 2048
    timeout_ms: 8000
    auth_profile: home_gateway_user
```

配置中的 endpoint、认证 profile、工具 allowlist 和预算由管理员管理。用户输入、Skill、模型输出都不能修改这些字段。

### 5.2 工具发现与本地注册

1. Gateway 在启动或配置刷新后与 MCP server 协商能力。
2. 获取 `tools/list` 后，仅接受 allowlist 中的名字。
3. 为每个接受的工具保存名称、描述、输入 schema、版本和风险级别。
4. Sidecar 为每个接受的工具生成在 `catalog_revision` 内稳定的 `route_id` 和符合
   `[A-Za-z0-9_-]{1,64}` 的 `public_name`。
5. 设备 glue 使用现有 `agent_register_tool()` 将每个工具注册为
   `mcp_<server>_<tool>`，并保存 `route_id → callback context` 映射。
6. cAGENT 继续通过现有 tool registry、guard 和 policy 执行这些代理工具。

当前不注册单一 `gateway_call` 聚合工具。MCP 总工具数上限为 4；超过上限时按运行时
allowlist priority 降序、再按 `route_id` 字典序稳定选择，并验证 tool schema buffer 与
OpenAI request buffer。

### 5.3 调用路径

```text
LLM tool_call
  -> cAGENT tool registry
  -> cAGENT policy callback
  -> mcp_* remote tool callback
  -> authenticated HTTP RPC v1
  -> MCP Gateway allowlist + argument validation
  -> MCP tools/call
  -> normalized result
  -> cAGENT session tool message
  -> LLM final response
```

请求携带 `request_id`、`trace_id`、deadline 与 `route_id`。Gateway 必须把 trace 记录在
审计日志中，并将 deadline 传递到 MCP 调用，避免 Agent 取消后网关继续执行高风险动作。

## 6. Gateway 与 cAGENT 的轻量 RPC

设备端只实现两个固定 endpoint。默认 sidecar 端口为 `18800`；QEMU 使用
`http://10.0.2.2:18800`，真机使用同网段 host。响应必须是带 `Content-Length` 的
HTTP/1.1 JSON；设备端不处理 SSE 或 chunked body。

`GET /v1/tools` 返回工具发现结果：

```json
{
  "version": 1,
  "catalog_revision": "amap-20260805-1",
  "tools": [{
    "route_id": "amap:weather",
    "server": "amap",
    "name": "weather",
    "public_name": "mcp_amap_weather",
    "description": "Get weather for a city.",
    "input_schema": {"type":"object","properties":{"city":{"type":"string"}}},
    "risk": "read_only",
    "timeout_ms": 8000
  }]
}
```

`POST /v1/call` 请求：

```json
{
  "version": 1,
  "request_id": "...",
  "trace_id": "...",
  "deadline_ms": 8000,
  "route_id": "amap:weather",
  "arguments": {"city": "北京"}
}
```

成功和失败响应：

```json
{"version":1,"request_id":"...","ok":true,
 "content":{"weather":"晴","temperature_c":26}}

{"version":1,"request_id":"...","ok":false,
 "error":{"code":"unavailable","retryable":true,"message":"..."}}
```

`route_id` 是实际路由身份，`public_name` 只给 LLM 使用；设备不能根据 public name 反推
server URL。错误码固定为 `not_found`、`unavailable`、`timeout`、`denied`、`invalid`、
`limit`。sidecar 对相同 `request_id` 保存短期结果；有副作用工具没有幂等保证时不得因网络
错误自动重试。

## 7. MCP Server/exporter 模式（未来）

本节不属于任务 C 的 P1-P3，不要求修改 cAGENT core。只有出现明确外部 Host 接入需求后，
才重新评审工具枚举/schema 导出、按名安全执行和入站认证。

Gateway 可选择性向外部 Host 暴露以下能力：

| MCP 类型   | 示例                                                  | 默认权限           |
| -------- | --------------------------------------------------- | -------------- |
| Tool     | `home.get_status`、`home.set_light`、`home.run_scene` | 查询默认可用；控制需显式授权 |
| Resource | `home://devices`、`home://rooms/bedroom/state`       | 只读、脱敏、大小受限     |
| Prompt   | `home-assistant-safe-control`                       | 用户显式选择，不自动注入   |

`set_light` 等 tool 仍必须经过 smart\_home policy。MCP Server 不能因为外部 Host 已经做过确认，就绕开设备级权限和参数校验。

对 Streamable HTTP：应在网关验证 `Origin`，默认只绑定 localhost 或家庭 LAN；使用 TLS 和 Bearer token；token 必须校验受众与 scope。不要采用旧 HTTP+SSE transport 作为新实现的唯一依赖。

## 8. 安全模型

### 8.1 信任边界

```text
不可信：LLM 输出、外部 MCP 文本、远端 server 描述、网络包
半可信：用户批准的 MCP server、家庭 LAN
可信：本地 policy、设备密钥、Gateway 配置 allowlist
```

外部 MCP Resource、Prompt、tool description 都可能含 prompt injection。它们只能作为数据，不能改变 allowlist、Policy、设备权限、认证配置或系统 prompt 的强制规则。

### 8.2 最低控制项

1. 每个 server 使用独立身份和最小 scope；禁止 token passthrough。
2. URL、工具 allowlist、最大结果大小、timeout、风险级别均为静态管理配置。
3. 控制类工具默认关闭；门锁、摄像头、燃气、支付等高风险能力第一阶段不暴露。
4. Gateway 与设备端均验证参数范围；不能只信任 JSON Schema。
5. 所有调用记录 `trace_id`、调用者、工具、摘要化参数、结果和耗时；日志不得记录 API Key、Bearer token 或完整敏感状态。
6. 超时、取消或连接断开后，查询真实设备状态；禁止无界重试。

## 9. Xiaomi / Matter 接入位置

小米生态不应直接改变 MCP 设计。正确边界如下：

```text
MCP Host / external service
          |
      MCP Gateway
          |
     device_service
      /          \
Matter adapter   authorized vendor adapter
      |                 |
Matter-capable      approved Xiaomi service / bridge
Xiaomi device
```

优先使用 Matter adapter 接入具备相应能力的小米设备或网关。对于非 Matter 存量设备，只有在获得正式、可维护的厂商授权接口后才增加 vendor adapter；不把逆向云接口或米家账号 token 纳入正式设计。

## 10. 分期实施

### P1：文档和本地 PoC

1. 冻结本文 HTTP RPC v1、默认端点、错误码与审计字段。
2. 使用 fake MCP server 和 sidecar，验证标准 initialize/tools/list/tools/call。
3. cAGENT 全量注册最多 4 个 `mcp_*` 工具，验证 deadline、allowlist、schema 和结果上限。

### P2：受控 MCP Client

1. Gateway 实现 MCP 初始化和 `tools/list` / `tools/call`。
2. 启用 server allowlist、工具 schema 缓存和版本记录。
3. 通过 catalog diff 更新 cAGENT 动态工具，并接入现有 tool enable/disable UI。

### P3：smart\_home/真机集成

1. QEMU 与 BOX-3 连接 host sidecar，完成真实外部 MCP 工具演示。
2. 增加设备 service token、结构化 trace、断线/超时/错误降级。
3. 保存 MCP Inspector/兼容 Host 与设备端 `mcp_*` 调用证据。

### P4：生产化

1. TLS/mTLS、密钥轮换、设备/用户/家庭级 scopes。
2. 协议版本兼容矩阵、升级策略和更多 transport 评估。
3. MCP exporter/server、审计导出、速率限制和端到端 tracing 另行设计。

## 11. 验收用例

| 用例                       | 预期                               |
| ------------------------ | -------------------------------- |
| server 提供未 allowlist 的工具 | Gateway 不注册、不暴露给 LLM             |
| MCP tool 返回超过预算          | Gateway 截止并返回结构化 `limit` 错误      |
| Agent 被取消                | gateway 调用取消或在 deadline 后停止；不再重试 |
| 外部 Resource 含注入指令        | 只作为数据处理，不修改 policy/配置            |
| 已禁用 smart\_home 工具       | 无法通过 MCP 绕过本地 tool guard         |
| 无效 token 或错误 audience    | MCP Server 返回认证失败，不执行工具          |
| 同一 request id 重试          | 返回短期缓存结果；无幂等保证的副作用工具不重复发送      |

## 12. 参考资料

- [MCP Architecture](https://modelcontextprotocol.io/docs/learn/architecture)
- [MCP Transports](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)
- [MCP Authorization](https://modelcontextprotocol.io/specification/2025-06-18/basic/authorization)

文档中的 MCP 版本和 transport 细节应在实现启动前再次核对官方规范；Gateway 应记录实际协商的协议版本，不能假设所有 server 都支持同一代 transport。
