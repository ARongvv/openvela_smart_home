# smart_home Node gateway 联调

启用 `CONFIG_SMART_HOME_NODE_GATEWAY=y` 后，`smart_home` 是可信的 OpenClaw
Node gateway：它在 `0.0.0.0:18790` 监听 WebSocket，验证 Node 的共享 token，随后将
Node 上报的命令动态注册到本机 cAGENT。

本实现只负责 Node 接入和工具生命周期；LVGL 的 Node 状态、远程工具开关和手机端展示将在
后续阶段接入。工具仍遵循 cAGENT 的普通 registry，不引入 provider 懒发现。

## 运行时凭据

在目标设备创建 `/data/smart_home/secrets.json`。共享 token 不能放入 defconfig、日志或
仓库；Goldfish 演示可使用随机长字符串，真机应优先替换为安全存储后端。

```json
{
  "version": 1,
  "model": { "api_key": "" },
  "node_gateway": { "shared_token": "replace-with-a-random-demo-token" },
  "mcp_bridge": { "service_token": "" }
}
```

启动时 gateway 只读取 `version` 与 `node_gateway.shared_token`。文件不存在、格式不正确、
版本不是 `1` 或 token 为空时，`smart_home_agent_app_init()` 返回失败；这是避免无凭据
监听的有意行为。

## 两节点演示

复用同一份 `sensor_node` 固件，准备两份运行时配置，二者的 `endpoint` 与 `auth_token`
必须指向同一个 smart_home gateway。

```json
// living_sensor.json
{
  "version": 1,
  "endpoint": "ws://10.0.2.2:18790/",
  "auth_token": "replace-with-a-random-demo-token",
  "node_id": "living_sensor",
  "display_name": "Living Room Sensor",
  "profile": "temperature",
  "temperature_c": 29.1
}
```

```json
// living_fan.json
{
  "version": 1,
  "endpoint": "ws://10.0.2.2:18790/",
  "auth_token": "replace-with-a-random-demo-token",
  "node_id": "living_fan",
  "display_name": "Living Room Fan",
  "profile": "fan"
}
```

当 gateway 位于 Goldfish guest 内时，宿主机必须把 TCP `18790` 转发到该 guest；两个
sensor_node guest 再通过各自的 `10.0.2.2:18790` 访问宿主机转发端口。真机部署则直接把
endpoint 改为 smart_home 的局域网 IP。

两节点上线后，cAGENT registry 应出现以下三个 Node 工具，且 `group_id=10`：

| Node | 工具 |
|---|---|
| `living_sensor` | `node_living_sensor_get_temperature` |
| `living_fan` | `node_living_fan_set_fan` |

若使用第三个只读环境 Node，也按同一模式接入；工具名由 `node_<node_id>_<command>` 稳定生成。
Goldfish smart_home defconfig 将 `CAGENT_MAX_TOOLS` 设为 `24`，为 9 个本地工具、最多 8 个
Node 工具和后续 MCP 工具保留容量。

## 生命周期与并发

WebSocket reader 线程只处理协议、更新远程 catalog，并通过信号量唤醒 smart_home 的 catalog
worker。后者与 `agent_run()` 共用一把 application mutex，顺序执行
`agent_register_tool()` / `agent_unregister_tool()`；因此 Node 可以在没有用户对话时立即完成
注册，同时不会与模型读取工具表并发冲突。

Node 断线或同 ID 重连时，gateway 按 `connection_gen` 标记旧工具离线并排队注销。停机顺序为：
停止 gateway、排空注销 mutation、销毁 gateway/transport/catalog、最后销毁 cAGENT。
