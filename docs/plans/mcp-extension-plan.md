# cAGENT MCP 协议扩展方案：设备直连标准 MCP MVP

> 状态：2026-08-06，与 `docs/design/cagent-addons-design-rev2.md` 对齐。
>
> 任务 C 的 MVP 采用“**设备直连标准 MCP Server**”。`cagent_addons` 实现一个受限、
> 版本固定的 MCP Client Profile；不使用 sidecar 私有 RPC，也不修改 cAGENT core。
> sidecar 保留为后续适配 stdio、OAuth、SSE 或复杂 server 的可选部署方式。

## 1. 目标与边界

目标是让 smart_home 上的 cAGENT 发现并调用受控 MCP Server 的 Tool，同时保持 MCU 可预测的
内存、时延和安全边界。

```text
smart_home / cAGENT                         标准 MCP Server
-------------------                        --------------------------
agent_tool_t mcp_*  ← remote catalog ←  MCP Streamable HTTP `/mcp`
                                        initialize / tools/list / tools/call
```

本期支持：

1. 一个配置固定的远程 MCP Streamable HTTP endpoint；QEMU 默认可指向主机
   `http://10.0.2.2:<port>/mcp`。
2. 标准 JSON-RPC 生命周期：`initialize`、`notifications/initialized`、`tools/list`、
   `tools/call`。
3. allowlist 中最多 4 个工具的全量动态注册，名称为 `mcp_<server>_<tool>`。
4. 设备侧 policy、风险 flags、超时、结果大小和审计仍然生效。
5. 保存设备端 JSON-RPC 请求/响应摘要，作为任务 C 的可复现证据。

本期不支持：

1. stdio transport；它要求设备启动和监管 MCP 子进程。
2. SSE 流式响应、长连接 GET notification stream、旧 HTTP+SSE transport 自动回退。
3. Resources、Prompts、Sampling、Elicitation、Tasks、server→client request。
4. OAuth 授权码流程、token refresh、多 server 聚合和任意 endpoint 自动发现。
5. MCP exporter/server；即把 smart_home 工具暴露给外部 MCP Host 的反向方向。

这不是私有“简化协议”：设备消息仍符合标准 MCP JSON-RPC 与 Streamable HTTP。简化之处是
明确限制 client capabilities 和可接受 server 行为；不满足本 Profile 的 server 返回明确的
`unsupported`/`limit` 错误，而不是退化为非标准 `/v1/*` API。

## 2. 为什么不影响 cAGENT core

MCP 是 addon 的远程 backend，而不是 cAGENT 的新内核抽象：

```text
LLM tool_call
  -> cAGENT tool registry / policy / guard
  -> remote_tool callback
  -> caddons_mcp_bridge
  -> 标准 MCP tools/call
```

- `packages/cAGENT/` 不增加 MCP header、JSON-RPC 状态机或网络 API。
- `caddons_mcp_bridge` 只使用现有 `agent_register_tool()` 和 remote catalog mutation。
- 每个导入工具仍为普通 `agent_tool_t`：来源 `group_id` 为 MCP 组，`flags` 表示只读、
  影响状态或需要确认；`category_id` 仅由 smart_home 映射用于展示。
- 注册/注销与 `agent_run()` 仍由 smart_home 的单一应用 worker 串行，不把并发问题推给 core。

因此，后续从直连改为 sidecar 或增加第二种 transport 时，只替换 addon backend，不改变
Agent、Skill、模型 provider、policy 或本地工具。

## 3. MCP Client Profile v1

### 3.1 版本与 transport

MVP 将 `2025-03-26` 写入 Kconfig/配置和 golden fixture；不能以“最新”作为兼容承诺。
后续版本必须新增兼容矩阵和 fixture，不能静默替换。client 使用一个显式 endpoint，例如：

```text
http://10.0.2.2:18800/mcp       # 仅 QEMU/受控 LAN 开发
https://mcp.example.invalid/mcp # 真机与第三方服务
```

所有 POST 使用 UTF-8 JSON-RPC、`Content-Type: application/json`，并按协商结果发送
`MCP-Protocol-Version`。如果 initialize 响应返回 `Mcp-Session-Id`，client 保存该值并在后续
请求携带；若该 session 收到 HTTP 404，则清空状态并重新 initialize。停止时可 best-effort
发送 DELETE 结束 session，但失败不阻塞退出。

设备仅接受有界的同步 JSON body。HTTP header/body 超限、`text/event-stream`、chunked 无限流、
未知 JSON-RPC batch 或 server 发起 request 都被拒绝并记录摘要。

### 3.2 生命周期

```text
1. POST /mcp  initialize
2. 保存 protocolVersion、serverInfo、capabilities、可选 session id
3. POST /mcp  notifications/initialized
4. POST /mcp  tools/list
5. allowlist + schema 校验 + remote catalog mutation
6. Agent 调用 mcp_* -> POST /mcp tools/call
```

`tools/list` 的 name、description、`inputSchema` 与 annotations 全部是不可信网络输入。
description/schema 的上限使用 `CAGENT_ADDONS_MAX_DESCRIPTION_SIZE` 和
`CAGENT_ADDONS_MAX_SCHEMA_SIZE`；总工具数受 `CAGENT_ADDONS_MAX_MCP_TOOLS` 限制。若 server
返回分页 cursor，首期只有在能于固定页数/总工具预算内完成时才继续请求，否则返回 `limit`。

内部 identity 使用 `<server-id>:<tool-name>`；public name 由设备在清洗、长度和 registry
唯一性校验后生成 `mcp_<server>_<tool>`。LLM 永远不能提供 endpoint、JSON-RPC method 或
未注册 tool name。

### 3.3 调用与结果

设备调用的标准请求形态为：

```json
{
  "jsonrpc": "2.0",
  "id": "trace-42-3",
  "method": "tools/call",
  "params": {
    "name": "get_weather",
    "arguments": {"city": "北京"}
  }
}
```

网络 I/O 使用本地 monotonic deadline；不向 MCP server 发明私有 `deadline_ms` 字段。需要
关联 trace 时，使用标准 `_meta` 承载兼容的 trace context，或只在本地审计记录。

成功结果被限制大小并归一化为 cAGENT 的 UTF-8 JSON。HTTP、JSON-RPC 与 MCP error 统一映射为
`not_found`、`unavailable`、`timeout`、`denied`、`invalid`、`limit` 或 `unsupported`；调用
可能有副作用时，网络失败后不自动重试。

## 4. 安全与凭据

直连的关键代价是：MCP Server token 需要位于设备的受保护配置中。MVP 只允许独立、最小权限、
可撤销的 token；禁止把个人高权限账号、通用云 API key 或 OAuth refresh token 写入固件、
日志、截图或示例 JSON。

1. endpoint、协议版本、token、allowlist、风险、timeout、结果预算由管理员配置；LLM、
   Skill 和用户输入无权修改。
2. 真机访问第三方服务必须使用 HTTPS 和主机名/证书验证；plain HTTP 仅限 QEMU 或隔离 LAN。
3. 控制类、门锁、摄像头、燃气、支付等高风险工具首期不导入；server 发布它们也必须拒绝。
4. MCP description、result、Resource/Prompt 文本可能含 prompt injection。MVP 不导入
   Resource/Prompt，description 不能改变 system prompt、allowlist、policy 或认证配置。
5. 记录 trace id、server id、tool、参数摘要、状态和耗时；不得记录 Authorization header、
   token 或完整敏感状态。

## 5. 实施步骤与文件

### 步骤 1：冻结 Profile 与测试 fixture

- 在 `mcp_bridge.h` 固定 endpoint、协议版本、HTTP header/body、session 和错误码契约。
- 为 `initialize`、`tools/list`、`tools/call` 建立标准 JSON-RPC golden fixture；fixture 不含 token。
- 新增 `tests/integration/mock_mcp_server.py`：实现同一 Profile 的标准 `/mcp` server，支持
  正常、401、超时、错误 JSON、超长 body、session 404 和不支持 SSE 的测试情形。

### 步骤 2：实现 addon MCP client

- 将 `mcp_bridge.c` 从 sidecar RPC 骨架实现为 bounded HTTP/JSON-RPC client。
- 实现 initialize、session/protocol state、tools/list 解析、allowlist、catalog diff 与
  `tools/call` callback。
- 在 `CAGENT_ADDONS_MCP` 路径中同时链接 `remote_tool.c`；当前 Node gateway 专属的链接条件
  不能阻止 MCP-only 构建。
- host 单测使用 fake `caddons_http_request_fn`，覆盖错误码、schema、重连、旧 catalog
  draining 与不重试语义。

### 步骤 3：smart_home 装配

- 增加 `SMART_HOME_MCP_BRIDGE` Kconfig，选择 `CAGENT_ADDONS_MCP`。
- 新增 `smart_home_mcp_bridge.[ch]`，读取 endpoint、server id、token、allowlist 与 timeout，
  并与 Node 共用应用 mutation 串行边界。
- 在 system status/LVGL 设置页显示 MCP 状态、已发现工具和最后错误；不显示 token。
- goldfish defconfig 启用 MCP、TLS/证书依赖与 24 个工具预算；真实板端配置另行验证 Flash/RAM。

### 步骤 4：联调与交付

- 先运行 fake standard MCP server，完成 `mcp_*` 注册、Agent 调用与错误降级。
- 再接一个真实、只读、支持本 Profile 的 MCP Server，保存 initialize/tools/list/tools/call
  脱敏 trace。
- 验证断网、token 错误、session 失效、schema 超限、工具下线和 Agent 正在执行时 refresh。

## 6. 验收矩阵

| 用例 | 预期 |
| --- | --- |
| `initialize` 协商成功 | 保存版本和可选 session，随后发送 initialized |
| allowlist 外工具 | 不注册、不出现在 LLM schema |
| 合法 `tools/list` | 最多 4 个 `mcp_*` 工具进入 catalog，`group_id` 为 MCP 来源 |
| `tools/call` 成功 | 标准 JSON-RPC result 归一化为 cAGENT tool result |
| session 404 | 清空 session、重新 initialize，旧调用结构化失败 |
| SSE/chunked/服务端请求 | 明确 `unsupported`，不阻塞网络线程 |
| token 错误或 TLS 失败 | 结构化 `denied`/`unavailable`，本地和 Node 工具继续可用 |
| 超时或结果超限 | `timeout`/`limit`，无副作用工具也不无界重试 |
| core 回归 | 不修改 `packages/cAGENT/`；既有本地/Node 工具测试通过 |

## 7. sidecar 与 exporter（后续）

sidecar 适合 stdio-only server、OAuth token refresh、SSE/notifications、多 server 聚合、
凭据不能落在设备等场景。它是将来可选的标准 MCP client adapter，不应取代或伪装 MVP 的
设备直连标准协议。

MCP exporter/server 是相反方向：把 smart_home 工具暴露给外部 MCP Host。它需要独立评审
入站认证、Origin、限流、工具自省和安全执行，不能随 client MVP 一起实现。

## 8. 参考资料

- [MCP Architecture](https://modelcontextprotocol.io/docs/learn/architecture)
- [MCP Streamable HTTP transport](https://modelcontextprotocol.io/specification/2025-03-26/basic/transports)
- [MCP protocol changelog](https://modelcontextprotocol.io/specification/draft/changelog)

实现前再次核对官方的目标版本；任何新版本支持应作为明确的兼容矩阵条目，而非隐式升级。
