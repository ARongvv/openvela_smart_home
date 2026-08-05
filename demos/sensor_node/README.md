# sensor_node

`sensor_node` 是一个不依赖 cAGENT、LLM 或 LVGL 的 OpenClaw Node 示例。它通过
`cagent_addons` 的轻量 WebSocket Node client 连接 gateway，并按 profile 发布精确
schema 的命令：

| profile | 命令 | 行为 |
|---|---|---|
| `temperature` | `get_temperature` | 返回模拟温度，read-only，2 s deadline |
| `fan` | `set_fan` | 设置开关及可选风速，side-effect，3 s deadline |
| `combined` | 以上两个 | 默认值 |

## 运行配置

复制 `config.example.json` 到目标机 `/data/sensor_node.json`，并将
`auth_token` 替换为 gateway 使用的共享 token。token 只从运行时文件读取，不进入
defconfig，也不会写入日志。也可把配置路径作为第一个参数传入：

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

首次启动前，把示例复制到临时文件、填写 token，再写入 data 镜像：

```sh
cp openvela_smarthome/demos/sensor_node/config.example.json /tmp/sensor_node.json
${EDITOR:-vi} /tmp/sensor_node.json
mcopy -o -i cmake_out/vela_goldfish-sensor_node/vela_data.bin \
  /tmp/sensor_node.json ::sensor_node.json
./emulator.sh cmake_out/vela_goldfish-sensor_node/
```

先确认主机 gateway 监听 `0.0.0.0:18790`，再在 Goldfish NSH 执行
`sensor_node`。Goldfish 访问主机默认使用 `10.0.2.2`。重新生成 data 镜像后需要再次
写入配置。
