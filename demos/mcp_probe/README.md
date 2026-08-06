# mcp_probe

`mcp_probe` 是一个独立的 NuttX MCP 直连探针。它只创建最小 cAGENT、复用
`demos/smart_home/src/addons/smart_home_mcp_bridge.c`，并执行一次手动
`initialize`/`notifications/initialized`/`tools/list` 发现；不会启动 LVGL、Node
gateway、模型或 smart_home 本地工具。

## 构建接线

该应用与 smart_home 共用 MCP bridge 源码，因此在 openvela 工作区中需要同时接线：

```bash
ln -sfnT ../../openvela_smarthome/demos/smart_home packages/demos/smart_home
ln -sfnT ../../openvela_smarthome/demos/mcp_probe packages/demos/mcp_probe
```

Goldfish 配置仍可使用 `CONFIG_SMART_HOME_MCP_PROBE=y`，并从运行时文件读取：

- `/data/smart_home/mcp_bridge.json`
- `/data/smart_home/secrets.json`

探针启动后打印 `PASS` 或 `FAIL`，便于把 DNS/TLS/HTTP/MCP 协议问题与 LVGL
线程问题分离。详细的 fake server、HTTP/HTTPS 和故障注入步骤见
[`demos/smart_home/docs/mcp-client.md`](../smart_home/docs/mcp-client.md)。
