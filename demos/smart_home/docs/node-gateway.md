# smart_home Node gateway 联调

启用 `CONFIG_SMART_HOME_NODE_GATEWAY=y` 后，`smart_home` 是可信的 OpenClaw
Node gateway：它在 `0.0.0.0:18790` 监听 WebSocket，验证 Node 的共享 token，随后将
Node 上报的命令动态注册到本机 cAGENT。

本实现只负责 Node 接入和工具生命周期；LVGL 的 Node 状态、远程工具开关和手机端展示将在
后续阶段接入。工具仍遵循 cAGENT 的普通 registry，不引入 provider 懒发现。

本文以三个 Goldfish 实例为例：一个 smart_home gateway、两个 `sensor_node`。两个 Node
共发布三个远程工具，并由 LLM 完成“查询温度，再控制风扇”的跨设备调用。

```text
living_sensor (temperature) ──┐
                               ├─ 10.0.2.2:18790 ── adb forward ── smart_home
living_fan (combined) ────────┘                                      gateway
```

## 1. 前置条件和一次性接线

以下命令均从 openvela 工作区根目录执行。首次使用或软链接丢失时，建立 demo 和 board
配置的映射：

```sh
ln -sfnT ../../openvela_smarthome/demos/smart_home packages/demos/smart_home
ln -sfnT ../../openvela_smarthome/demos/sensor_node packages/demos/sensor_node

ln -sfnT ../../../../../openvela_smarthome/board/goldfish-arm64/configs/smart_home \
  vendor/openvela/boards/vela/configs/goldfish-smart_home
ln -sfnT ../../../../../openvela_smarthome/board/goldfish-arm64/configs/sensor_node \
  vendor/openvela/boards/vela/configs/goldfish-sensor_node
```

`goldfish-smart_home` 已启用 `SMART_HOME_NODE_GATEWAY`，其 Kconfig 会连带选择
`CAGENT_ADDONS`、Node protocol 和 Node gateway。该配置也把 `CAGENT_MAX_TOOLS` 设为
`24`，足以容纳 9 个本地工具、最多 8 个 Node 工具和后续 MCP 工具。

若构建环境尚未初始化，按本项目通常方式进入环境，例如：

```sh
source build/envsetup.sh
```

首次切换 board、切换 CMake/non-CMake 构建方式或遇到陈旧配置时，应使用一个新的输出目录或
先按自己的环境完成清理；不要让 smart_home 与 sensor_node 共用同一个输出目录。

## 2. 编译 smart_home gateway

```sh
./build.sh vendor/openvela/boards/vela/configs/goldfish-smart_home --cmake -j$(nproc)
```

成功标志是输出末尾出现：

```text
#### build completed successfully
```

本文后续假定产物目录为：

```text
cmake_out/vela_goldfish-smart_home/
```

如果实际构建脚本打印了不同目录，以实际目录替换本文命令中的路径。不要把 sensor_node 的
产物复制到该目录，也不要覆盖其中的 `vela_data.bin`。

## 3. 配置 gateway 的共享 token

Node gateway 仅从 `/data/smart_home/secrets.json` 读取共享 token；不能把 token 写入
defconfig、日志或仓库。准备一个仅供本次演示使用的临时文件：

```sh
mkdir -p /tmp/smart_home_node_demo
${EDITOR:-vi} /tmp/smart_home_node_demo/secrets.json
```

内容如下，将 token 替换为随机的非空字符串；两个 Node 必须使用完全相同的值：

```json
{
  "version": 1,
  "model": { "api_key": "" },
  "node_gateway": { "shared_token": "replace-with-a-random-demo-token" },
  "mcp_bridge": { "service_token": "" }
}
```

把文件写入 smart_home data 镜像。`mmd` 只在目录还不存在时执行一次：

```sh
mmd -i cmake_out/vela_goldfish-smart_home/vela_data.bin ::smart_home
mcopy -o -i cmake_out/vela_goldfish-smart_home/vela_data.bin \
  /tmp/smart_home_node_demo/secrets.json ::smart_home/secrets.json
```

若目录已存在，`mmd` 会报“File exists”；此时跳过该命令后继续执行 `mcopy` 即可。重新编译
或重新生成 `vela_data.bin` 后，需再次写入该文件。

启动时缺失文件、JSON 格式错误、`version` 不是 `1` 或 token 为空时，gateway **不会监听**
局域网端口，也不会接受匿名 Node；但默认情况下 `smart_home` 仍会进入 LVGL/本地工具/AI
对话界面，并记录 `Node gateway disabled` 状态。补齐配置后重启 `smart_home` 即可重试。

若正在做 CI 或专门的 Node 联调，希望把这类配置错误视为应用启动失败，可在 menuconfig
启用 `CONFIG_SMART_HOME_NODE_GATEWAY_REQUIRED=y`。该开关默认关闭，避免可选远程能力影响
本地智能家居的基本可用性。

## 4. 编译 sensor_node

同一个 `sensor_node` 固件可通过不同 JSON 配置模拟多个角色，不含 cAGENT、LLM 或 LVGL：

```sh
./build.sh vendor/openvela/boards/vela/configs/goldfish-sensor_node --cmake -j$(nproc)
```

成功后使用独立产物目录：

```text
cmake_out/vela_goldfish-sensor_node/
```

可选的 host 单元测试覆盖配置解析、profile、参数校验和故障传播；它不替代固件联通测试：

```sh
cmake -S demos/sensor_node/tests -B /tmp/sensor_node_tests
cmake --build /tmp/sensor_node_tests -j$(nproc)
ctest --test-dir /tmp/sensor_node_tests --output-on-failure
```

## 5. 为两个 Node 制作独立 data 镜像

当前 profile 的工具数量如下：

| Node | profile | 发布工具 | 数量 |
|---|---|---|---:|
| `living_sensor` | `temperature` | `get_temperature` | 1 |
| `living_fan` | `combined` | `get_temperature`、`set_fan` | 2 |

因此两个 Node 上线后，agent registry 恰好出现三个 Node 工具。`living_fan` 的
`combined` profile 仅用于当前演示凑齐“两个 Node、三个工具”的最小闭环；跨设备指令仍应先
调用 `living_sensor` 的温度工具，再调用 `living_fan` 的风扇工具。

创建两份配置，其中 `auth_token` 必须与第 3 节完全一致。`10.0.2.2` 是每个 Goldfish guest
看到的宿主机地址；第 7 节会将该端口转发到 smart_home guest。

```sh
${EDITOR:-vi} /tmp/smart_home_node_demo/living_sensor.json
```

```json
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

```sh
${EDITOR:-vi} /tmp/smart_home_node_demo/living_fan.json
```

```json
{
  "version": 1,
  "endpoint": "ws://10.0.2.2:18790/",
  "auth_token": "replace-with-a-random-demo-token",
  "node_id": "living_fan",
  "display_name": "Living Room Fan",
  "profile": "combined",
  "temperature_c": 26.0
}
```

不要直接反复修改同一个 `vela_data.bin` 后启动两个模拟器；那会使两个实例读取相同的
`/data/sensor_node.json`。复制完整产物目录，再分别注入配置：

```sh
cp -a cmake_out/vela_goldfish-sensor_node /tmp/vela_sensor_living
cp -a cmake_out/vela_goldfish-sensor_node /tmp/vela_sensor_fan

mcopy -o -i /tmp/vela_sensor_living/vela_data.bin \
  /tmp/smart_home_node_demo/living_sensor.json ::sensor_node.json
mcopy -o -i /tmp/vela_sensor_fan/vela_data.bin \
  /tmp/smart_home_node_demo/living_fan.json ::sensor_node.json
```

## 6. 启动 smart_home 并建立端口转发

先启动 gateway 模拟器：

```sh
./emulator.sh cmake_out/vela_goldfish-smart_home/
```

在其 NSH 中执行 `smart_home`。成功时 syslog 中应包含：

```text
smart_home: Node gateway listening on 0.0.0.0:18790
```

gateway 在 Goldfish guest 内，Node guest 不能直接访问它。因此在宿主机另开终端，先找出
smart_home emulator 的 ADB serial：

```sh
adb devices
adb -s <smart-home-serial> forward tcp:18790 tcp:18790
```

这会把宿主机的 TCP `18790` 转发至 smart_home guest 的 TCP `18790`。两个 sensor_node
均连接各自 guest 内看到的 `10.0.2.2:18790`，链路因此为：

```text
sensor_node guest → 10.0.2.2:18790 → adb forward → smart_home guest:18790
```

如果 ADB serial 只有一个，也仍建议使用 `adb -s`，避免后续启动两个 Node 后命令目标变得
不明确。端口已被其他本机服务占用时，先释放该端口或改用另一个端口，并同步修改
smart_home Kconfig、重新构建和两份 Node JSON。

## 7. 启动两个 sensor_node

在两个独立宿主机终端分别启动两个已复制的产物目录：

```sh
./emulator.sh /tmp/vela_sensor_living/
./emulator.sh /tmp/vela_sensor_fan/
```

各自进入 NSH 后运行：

```text
goldfish-sensor-node> sensor_node
```

正常启动会打印本节点的 `node_id`、endpoint、命令数量和配置路径。连接成功后保持该进程运行；
停止 smart_home、停止该进程或断开网络可验证断线与重连。不要在 Node 的命令回调中自停进程，
否则会制造 worker 自等待。

## 8. 验收步骤

按顺序检查：

1. smart_home 首先打印 `Node gateway listening`；若出现 `Node gateway disabled`，本地 UI
   仍可使用，但应先检查 `secrets.json` 是否已写入正确 data 镜像后重启应用。
2. 两个 sensor_node 都打印启动信息，且没有 token/endpoint 配置错误。
3. smart_home syslog 依次出现三条注册日志：

   ```text
   smart_home: Node tool registered: node_living_sensor_get_temperature
   smart_home: Node tool registered: node_living_fan_get_temperature
   smart_home: Node tool registered: node_living_fan_set_fan
   ```

4. 在 smart_home 输入要求模型“先查询客厅传感器温度；若高于 28°C，则打开客厅风扇”。
   cAGENT event timeline 应先记录 `node_living_sensor_get_temperature`，随后记录
   `node_living_fan_set_fan`；后者返回设备确认结果。
5. 关闭一个 Node。smart_home 应记录相应工具的 `unregistered` 日志；其他 Node 工具保持可用。
6. 重新启动同 ID Node。其工具再次注册，旧连接的迟到断开不会删除新工具。

第 4 步依赖已可访问的模型后端和有效 API key；第 1 至第 3 步不依赖 LLM，可单独证明协议、
认证、catalog 和动态注册均正常。

## 9. 常见问题

| 现象 | 首先检查 |
|---|---|
| gateway 显示 `disabled` | `/data/smart_home/secrets.json` 是否存在、version 是否为 1、token 是否非空；本地 UI 不受影响 |
| smart_home 因 gateway 启动失败退出 | 检查是否显式启用了 `SMART_HOME_NODE_GATEWAY_REQUIRED`；默认应安全降级 |
| Node 不上线且 endpoint 为 `10.0.2.2` | `adb -s <smart-home-serial> forward tcp:18790 tcp:18790` 是否仍在；宿主机端口是否被占用 |
| gateway 日志只有一个工具或没有工具 | 两个模拟器是否使用了不同 data 镜像；`node_id` 是否唯一；profile 是否与第 5 节一致 |
| LLM 没有调用远程工具 | 先确认三条 `registered` 日志；再检查模型是否支持 tool calling、prompt 是否明确要求先查询后控制 |
| Node 调用超时 | 保持 Node 进程运行，检查网络和故障注入 `fault.mode`；gateway 默认调用 deadline 为 10 秒 |
| 重新构建后配置消失 | 新的 `vela_data.bin` 覆盖了旧镜像，重新执行第 3、5 节的 `mcopy` |

## 10. 生命周期与并发

WebSocket reader 线程只处理协议、更新远程 catalog，并通过信号量唤醒 smart_home 的 catalog
worker。后者与 `agent_run()` 共用一把 application mutex，顺序执行
`agent_register_tool()` / `agent_unregister_tool()`；因此 Node 可以在没有用户对话时立即完成
注册，同时不会与模型读取工具表并发冲突。

Node 断线或同 ID 重连时，gateway 按 `connection_gen` 标记旧工具离线并排队注销。停机顺序为：
停止 gateway、排空注销 mutation、销毁 gateway/transport/catalog、最后销毁 cAGENT。
