# tls_probe

`tls_probe` 是一个独立的 ESP32-S3-BOX-3 网络诊断应用，只验证：

```text
DNS -> TCP connect -> TLS 1.2 handshake
```

它不启动 LVGL、smart_home、MCP、Node gateway、HTTP 请求或模型调用，适合
定位 `api.deepseek.com` 的 DNS/TCP/TLS 问题。

## 接入

在 openvela 工作区执行：

```sh
ln -sfnT ../../openvela_smarthome/demos/tls_probe packages/demos/tls_probe
```

在 BOX-3 配置中启用 `CONFIG_TLS_PROBE=y`，然后重新生成配置并编译。

## NSH 用法

```text
tls_probe
tls_probe api.deepseek.com 443
tls_probe api.deepseek.com 443 --repeat 3
```

输出包括解析到的 IPv4 地址、连接阶段、底层 socket fd、TLS 握手结果和
错误码。连接目标主机名同时作为 TLS SNI。第一版使用 cAGENT 已有的
`ov_tls_*` API，因此不会额外实现一套 mbedTLS 协议栈。

## 结果解释

- `TLS handshake OK`：BOX-3 到服务端的 TLS 链路可用；smart_home 的失败应继续检查 HTTP、线程或 Agent runtime 上下文。
- `TLS handshake FAILED`：优先检查 BOX-3 的 Wi-Fi、DNS、socket 或 mbedTLS 配置，并对比不同解析地址的结果。
- 多次重复结果不一致：说明网络路径或 CDN 节点可能不稳定。
