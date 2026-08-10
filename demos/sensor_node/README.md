# sensor_node

`sensor_node` 是一个不依赖 cAGENT、LLM 或 LVGL 的 OpenClaw Node 示例。它通过
`cagent_addons` 的轻量 WebSocket Node client 连接 gateway，并按 profile 发布精确
schema 的命令：

| profile | 命令 | 行为 |
|---|---|---|
| `temperature` | `get_temperature` | 返回模拟温度，read-only，2 s deadline |
| `fan` | `set_fan` | 设置开关及可选风速，side-effect，3 s deadline |
| `combined` | 以上两个 | 默认值 |

Goldfish `sensor_node` 配置启用了 `CONFIG_SENSOR_NODE_AUTOCONFIG`。首次执行
`sensor_node` 时，若 `/data/sensor_node.json` 不存在，程序会按 defconfig 中的
`SENSOR_NODE_AUTOCONFIG_*` 参数创建一个 `living_fan` 配置；已有文件不会被覆盖。
该能力仅用于自包含模拟器测试，生产配置应保持关闭，并由部署流程提供运行时文件。

## 运行配置

复制 `config.example.json` 到目标机 `/data/sensor_node.json`，并将
`auth_token` 替换为 gateway 使用的共享 token。常规部署中 token 只从运行时文件
读取，不进入 defconfig，也不会写入日志。Goldfish 自动配置是仅供测试的例外，它会
将 defconfig 中的测试 token 写入该运行时文件。也可把配置路径作为第一个参数传入：

```sh
sensor_node /data/sensor_node.json
```

字段约束：

- `version` 必须为 `1`；`endpoint` 当前只接受 `ws://`；
- `node_id` 只允许字母、数字、`_`、`-`，最长 32 字符；
- `profile` 为 `temperature`、`fan` 或 `combined`；
- `temperature_c` 可选，范围 `-40.0..125.0`，默认 `26.5`；
- `fault.mode` 为 `none`、`delay` 或 `error`；`command` 为空表示作用于
  profile 中的全部命令，`delay_ms` 最大 60000。

`delay` 用于验证 gateway 的真实 deadline；`error` 用于验证远程错误传播。断线和
重连请通过停止 gateway、停止 Node 进程或断开网络来测试，避免命令回调自停造成线程
自等待。

## 代码架构

示例按职责拆成五个小模块，Node/OpenClaw 线协议仍完全由 `cagent_addons` 提供：

| 模块 | 职责 |
|---|---|
| `sensor_node_main.c` | 参数、信号和进程生命周期 |
| `sensor_node_app.c` | 装配配置、设备、工具、transport 和 Node client |
| `sensor_node_config.c` | 有版本的运行时 JSON 配置及约束校验 |
| `sensor_node_device.c` | 模拟设备状态和故障注入 |
| `sensor_node_tools.c` | 精确 schema、JSON 参数与设备 API 的适配 |

这种边界允许把 `sensor_node_device.c` 替换成真实传感器/执行器适配，而不修改
OpenClaw 注册和连接逻辑。当前 Node client 串行执行命令，设备状态采用单一所有者；
如果未来加入本地 UI 或其他并发访问者，应在 device 层增加互斥保护。

## Host 单元测试

配置解析、profile/metadata、参数校验、设备状态和故障传播可脱离 NuttX 测试：

```sh
cmake -S demos/sensor_node/tests -B demos/sensor_node/tests/build
cmake --build demos/sensor_node/tests/build -j4
ctest --test-dir demos/sensor_node/tests/build --output-on-failure
```

## Goldfish 构建

项目配置位于 `board/goldfish-arm64/configs/sensor_node/defconfig`。按项目工作区接线后：

```sh
ln -sfnT ../../openvela_smarthome/demos/sensor_node packages/demos/sensor_node
ln -sfnT ../../../../../openvela_smarthome/board/goldfish-arm64/configs/sensor_node \
  vendor/openvela/boards/vela/configs/goldfish-sensor_node
./build.sh vendor/openvela/boards/vela/configs/goldfish-sensor_node --cmake -j$(nproc)
```

Goldfish `sensor_node` 默认会首次启动时生成 `living_fan` 配置，无需 ADB 或修改
data 镜像。Hub 的 `node_gateway.shared_token` 必须与
`CONFIG_SENSOR_NODE_AUTOCONFIG_TOKEN` 相同。若要测试其他节点，先将配置写入
`/data/sensor_node.json`，它会优先于自动配置：

```sh
cp openvela_smarthome/demos/sensor_node/config.example.json /tmp/sensor_node.json
${EDITOR:-vi} /tmp/sensor_node.json
adb -s emulator-5556 push /tmp/sensor_node.json /data/sensor_node.json
```

先确认主机 gateway 监听 `0.0.0.0:18790`，再在 Goldfish NSH 执行
`sensor_node`。Goldfish 访问主机默认使用 `10.0.2.2`。重新生成 data 镜像后需要再次
写入配置。

## Goldfish Hub/Node 联调

Hub 与 Node 是两个独立的 Goldfish 模拟器。二者各自的 `eth0` 都可能显示
`10.0.2.15`，这是各自 QEMU 用户网络的地址，不表示处于同一个二层网络。Node 配置中的
`10.0.2.2` 指向宿主机；宿主机再通过 Hub 模拟器控制台的 `redir` 将 TCP 流量送到 Hub
guest 的 Node gateway。

1. 先启动 Hub，并在 Hub NSH 中联网、启动 `smart_home`。启动日志应包含：

   ```text
   [caddons_ws] server listening host=0.0.0.0 port=18790 path=/
   [smart_home_node] gateway listening on 0.0.0.0:18790
   ```

2. 在宿主机为 Hub 创建端口重定向。`5554` 是 Hub 实例的 emulator console 端口；多
   实例时先用 `adb devices` 确认 Hub 对应的端口，再替换变量值：

   ```bash
   HUB_CONSOLE_PORT=5554
   {
     printf 'auth %s\n' "$(cat "$HOME/.emulator_console_auth_token")"
     printf 'redir add tcp:18790:18790\n'
     printf 'redir list\n'
     printf 'quit\n'
   } | nc 127.0.0.1 "$HUB_CONSOLE_PORT"
   ```

   预期 `redir list` 包含 `tcp:18790 => 18790`。其含义是宿主机 `127.0.0.1:18790`
   被转发到 Hub guest 的 `:18790`。不要使用 `adb forward tcp:18790 tcp:18790`：它能
   建立宿主机 TCP 监听，但不会把这条 Goldfish guest 链路正确送入 Node gateway。

   若该端口已有旧映射，先执行一次 `redir del tcp:18790`，再重新 `redir add`。

3. 启动 Node 模拟器，确认 `eth0` 已获取地址后只运行一次 `sensor_node`：

   ```text
   goldfish-sensor-node> ifup eth0
   goldfish-sensor-node> renew eth0
   goldfish-sensor-node> sensor_node
   ```

   自动配置会创建 `/data/sensor_node.json`，其 endpoint 已是
   `ws://10.0.2.2:18790/`。正常日志会依次停在：

   ```text
   sensor_node: state=connecting reason=ok(0)
   sensor_node: state=ws-up reason=ok(0)
   sensor_node: state=challenged reason=ok(0)
   sensor_node: state=registered reason=ok(0)
   ```

`sensor_node` 是常驻程序。同一个 `node_id`（例如默认的 `living_fan`）只能启动一个
实例；若启动两个实例，Hub 会按设计接受最新连接并关闭旧连接，两端就会反复出现
`registered` 与 `disconnected reason=network(-6)`。遇到该现象，在 Node NSH 用 `ps`
确认重复任务并用 `kill <PID>` 结束多余实例，或重启 Node 模拟器后只启动一次。

稳定注册后，可在 Hub 的 Console 模式中用 `node status` 查看
`node_living_fan_set_fan` 等远程工具；再通过一条要求控制风扇的智能家居对话验证
gateway 到 Node 的实际调用。
