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
