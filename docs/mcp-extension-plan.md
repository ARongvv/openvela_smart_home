# cAGENT MCP 协议扩展方案

## 1. 目标与架构决策

本方案为 `packages/cAGENT` 定义 MCP（Model Context Protocol）扩展边界，使 smart_home 能连接外部 MCP 能力，也能在需要时向外部 AI Host 暴露受控的家庭工具。

**架构决策：完整 MCP 协议优先部署在家庭网关或 sidecar；cAGENT 端只接入稳定、受限的桥接接口。**

理由：MCP 包含 JSON-RPC 生命周期、能力协商、工具发现、HTTP transport、认证与协议演进。将这些长期变化的能力全部放入 ESP32/NuttX 固件会增大 Flash/RAM、攻击面和维护成本。cAGENT 的核心定位仍然是受限 ReAct loop、工具、Skill、session 和 runtime 抽象。

```text
                 +---------------------+
                 | External AI Host    |
                 | Claude / IDE / App  |
                 +----------+----------+
                            | MCP server mode (optional)
                            v
 +-------------+   local RPC/MQTT   +----------------------------+
 | cAGENT      | <----------------> | MCP Gateway / Sidecar      |
 | smart_home  |                    | MCP client + MCP server    |
 +------+------+                    +-------------+--------------+
        |                                             |
        | local tools                                 | Streamable HTTP / stdio
        v                                             v
 device_service                              external MCP servers
                                                      / Matter bridge /
                                                      vendor integrations
```

MCP 是 Agent 的上下文与工具交换协议，不是设备实时总线。设备控制继续使用 `device_service`、Matter、MQTT 或本地 RPC；MCP Gateway 只将这些能力包装为可发现、可调用、受授权的工具和资源。

## 2. 范围

### 2.1 支持的目标

1. cAGENT 调用网关转发的 MCP 工具。
2. 将 smart_home 的部分查询和控制能力暴露为 MCP Server。
3. 将设备状态、场景目录、审计记录作为 MCP Resource。
4. 对每个 MCP server、tool 和调用建立明确的权限、超时、大小限制和审计。

### 2.2 不在第一阶段实现

1. 在 MCU 上启动任意外部子进程，因此不支持 MCU 端 stdio MCP client。
2. 将任意远程 MCP tool 无筛选地注册给 LLM。
3. MCP server 直接暴露到公网。
4. 由 MCP server 反向要求 cAGENT 进行模型采样、用户输入或文件系统访问。
5. 将 MCP 协议对象作为 cAGENT 核心 public API 的必选依赖。

## 3. MCP 与 cAGENT 的对象映射

| MCP primitive | cAGENT / smart_home 映射 | 处理原则 |
|---------------|---------------------------|----------|
| Tool | `agent_tool_t` | 仅允许显式批准的工具；参数 schema 在网关校验 |
| Resource | context provider 或按需 `read_resource` 工具 | 默认摘要化，避免压垮 context buffer |
| Prompt | smart_home Skill 或受控 prompt 模板 | 视为不可信外部文本，不能授予执行权限 |
| Progress / notification | cAGENT event callback | 入队到 UI/应用 worker，回调不可阻塞 |
| MCP auth | Gateway 的身份和 token 管理 | MCU 不保存第三方长效 token |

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

在设备或网关上把 smart_home 工具直接映射为 MCP `tools/list` 与 `tools/call`。

优点：可被桌面 AI Host、调试工具或自动化平台发现。缺点：需要完整入站认证、Origin 校验、限流和网络暴露治理。首期仅建议在 localhost 或受控局域网网关运行。

### 4.3 方案 C：MCP Gateway / Sidecar（推荐）

网关运行完整 MCP SDK。它面向外部是 MCP Client/Server，面向 cAGENT 是固定版本、最小化的本地 RPC 或 MQTT 接口。

优点：把可变协议和 OAuth 留在易升级的 Linux 环境；cAGENT 保持轻量；可统一审计和策略。缺点：需要维护一个网关服务。

本项目首期采用方案 C，并保留方案 B 作为网关上的可选功能。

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
4. Gateway 向 cAGENT 发布静态的 `gateway.mcp_call`，或发布经过命名空间化的代理工具，例如 `mcp_home_set_light`。
5. cAGENT 仍通过现有 `agent_register_tool()`、tool guard 和 policy 执行这些代理工具。

对于 MCU，建议优先只注册一个固定 schema 的 `gateway_call` 工具；对于网关/Linux profile，可按工具拆分注册以提高模型可读性。无论哪种模式，都要限制可见工具数，避免超出 `CAGENT_MAX_TOOLS` 与 tool schema buffer。

### 5.3 调用路径

```text
LLM tool_call
  -> cAGENT tool registry
  -> cAGENT policy callback
  -> gateway proxy tool
  -> local authenticated RPC/MQTT
  -> MCP Gateway allowlist + argument validation
  -> MCP tools/call
  -> normalized result
  -> cAGENT session tool message
  -> LLM final response
```

请求携带 `trace_id`、`tool_call_id`、deadline 与 idempotency key。Gateway 必须把 trace 记录在审计日志中，并将 deadline 传递到 MCP 调用，避免 Agent 取消后网关继续执行高风险动作。

## 6. Gateway 与 cAGENT 的轻量 RPC

推荐 RPC 包含最小字段：

```json
{
  "version": 1,
  "request_id": "...",
  "trace_id": "...",
  "deadline_ms": 8000,
  "tool": "home.set_light",
  "arguments": {"room": "bedroom", "on": true, "brightness": 10}
}
```

响应：

```json
{
  "version": 1,
  "request_id": "...",
  "status": "confirmed",
  "result": {"device_id": "matter:1/3", "on": true, "brightness": 10},
  "error": null
}
```

该 RPC 可以基于本地 HTTPS、Unix socket（Linux 网关）或 MQTT。对 MQTT：command topic 应包含 request id；response topic 应与请求一一关联；不得把用户 access token 放在 topic 或 payload 日志中。

## 7. MCP Server 模式

Gateway 可选择性向外部 Host 暴露以下能力：

| MCP 类型 | 示例 | 默认权限 |
|----------|------|----------|
| Tool | `home.get_status`、`home.set_light`、`home.run_scene` | 查询默认可用；控制需显式授权 |
| Resource | `home://devices`、`home://rooms/bedroom/state` | 只读、脱敏、大小受限 |
| Prompt | `home-assistant-safe-control` | 用户显式选择，不自动注入 |

`set_light` 等 tool 仍必须经过 smart_home policy。MCP Server 不能因为外部 Host 已经做过确认，就绕开设备级权限和参数校验。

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

1. 定义 Gateway RPC v1、错误码与审计字段。
2. 使用 mock MCP server，在 Linux 主机实现 `home.get_status` 和 `home.set_light`。
3. cAGENT 注册一个固定的 gateway proxy tool，验证 timeout、allowlist、JSON 结果上限。

### P2：受控 MCP Client

1. Gateway 实现 MCP 初始化和 `tools/list` / `tools/call`。
2. 启用 server allowlist、工具 schema 缓存和版本记录。
3. 将 Gateway 工具映射回 cAGENT，并接入现有 tool enable/disable UI。

### P3：MCP Server

1. 在 Gateway 以 localhost 模式公开 smart_home 查询工具。
2. 增加局域网 TLS、认证、Origin 校验和控制工具 scope。
3. 用 MCP Inspector 或兼容 Host 验证工具/资源/错误语义。

### P4：生产化

1. OAuth 2.1、密钥轮换、设备/用户/家庭级 scopes。
2. 协议版本兼容矩阵与升级策略。
3. 审计导出、速率限制、异常检测和端到端 tracing。

## 11. 验收用例

| 用例 | 预期 |
|------|------|
| server 提供未 allowlist 的工具 | Gateway 不注册、不暴露给 LLM |
| MCP tool 返回超过预算 | Gateway 截止并返回结构化 `limit` 错误 |
| Agent 被取消 | gateway 调用取消或在 deadline 后停止；不再重试 |
| 外部 Resource 含注入指令 | 只作为数据处理，不修改 policy/配置 |
| 已禁用 smart_home 工具 | 无法通过 MCP 绕过本地 tool guard |
| 无效 token 或错误 audience | MCP Server 返回认证失败，不执行工具 |
| 同一 idempotency key 重试 | 高风险命令不重复发送 |

## 12. 参考资料

- [MCP Architecture](https://modelcontextprotocol.io/docs/learn/architecture)
- [MCP Transports](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)
- [MCP Authorization](https://modelcontextprotocol.io/specification/2025-06-18/basic/authorization)

文档中的 MCP 版本和 transport 细节应在实现启动前再次核对官方规范；Gateway 应记录实际协商的协议版本，不能假设所有 server 都支持同一代 transport。
