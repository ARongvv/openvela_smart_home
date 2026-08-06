# smart_home 标准 MCP 直连联调

> MVP 实现 `2025-03-26` MCP Streamable HTTP 的 tools-only Profile。设备直接发送
> `initialize`、`notifications/initialized`、`tools/list` 与 `tools/call`；不是私有
> `/v1/*` 协议，也不需要 sidecar。

## 1. 启用与配置

Goldfish smart_home defconfig 需要开启：

```text
CONFIG_SMART_HOME_MCP_BRIDGE=y
CONFIG_CAGENT_ADDONS_MCP=y
CONFIG_CAGENT_MAX_TOOLS=24
```

将 `config/secrets.example.json` 复制为设备端
`/data/smart_home/secrets.json`，保留已有模型/Node 配置，并填充 `mcp_bridge`。QEMU 开发的
最小配置如下；`10.0.2.2` 是 guest 访问宿主机的固定地址：

```json
{
  "version": 1,
  "mcp_bridge": {
    "host": "10.0.2.2",
    "port": 18800,
    "path": "/mcp",
    "server_id": "weather",
    "authorization": "",
    "tools": [
      {"name": "get_weather", "risk": "read_only", "timeout_ms": 5000}
    ]
  }
}
```

`authorization` 是完整 HTTP header 值（例如 `Bearer <limited-token>`），不能填 token
字段名或含换行。allowlist 是设备 policy：Server 即使发布其他工具也不会注册。

## 2. QEMU fake server

在宿主机启动仓库自带、符合相同 Profile 的 fake server：

```bash
cd /home/arongw/openvela/openvela_smarthome
python3 tests/integration/mock_mcp_server.py --port 18800
```

启动 smart_home 后，日志应依次出现 MCP 连接与 `mcp_weather_get_weather` 注册。使用模型对话
询问天气，可验证 tool call；fake server 返回确定性文本，便于录制演示证据。

## 3. 边界与故障预期

- 缺少、损坏或空 allowlist 的配置会禁用 MCP bridge；除非开启
  `SMART_HOME_MCP_BRIDGE_REQUIRED`，本地和 Node 功能继续启动。
- HTTP 401/403、协议版本错误、SSE/chunked 响应、超长 header/body 均结构化失败，不注册
  未验证工具。
- 当前适配器刻意只实现关闭连接的 plain HTTP/1.1，限 QEMU/隔离 LAN；真机/第三方服务必须
  在接入前补 TLS 与证书/主机名校验，不能将此版本用于公网。
- `Mcp-Session-Id` 会在后续请求携带；Server 返回 404 时 client 重新 initialize 一次。

完整的协议、内存上限与安全边界见
[`docs/plans/mcp-extension-plan.md`](../../../docs/plans/mcp-extension-plan.md)。
