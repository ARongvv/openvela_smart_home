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
tls_probe --thread api.deepseek.com 443 --repeat 5
```

输出包括解析到的 IPv4 地址、连接阶段、底层 socket fd、TLS 握手结果和
错误码。连接目标主机名同时作为 TLS SNI。第一版使用 cAGENT 已有的
`ov_tls_*` API，因此不会额外实现一套 mbedTLS 协议栈。

`--thread` 让每次 attempt 在一个新建并 join 的 pthread 中运行。该线程
请求 64 KiB 栈，并继承 `tls_probe` 主任务的调度参数，匹配 LVGL
`smart_home` 每次用户请求创建 agent worker 的关键运行条件。输出会额外
显示 worker 的线程 ID、调度策略、优先级和实际栈容量，可用于比较
控制台模式与 LVGL agent worker 的 TCP/TLS 行为。

## 结果解释

- `TLS handshake OK`：BOX-3 到服务端的 TLS 链路可用；smart_home 的失败应继续检查 HTTP、线程或 Agent runtime 上下文。
- `TLS handshake FAILED`：优先检查 BOX-3 的 Wi-Fi、DNS、socket 或 mbedTLS 配置，并对比不同解析地址的结果。
- 多次重复结果不一致：说明网络路径或 CDN 节点可能不稳定。
- 普通模式成功但 `--thread` 失败：优先排查 pthread 调度、网络 worker 和
  线程上下文；此时 LVGL 不是必要条件。
