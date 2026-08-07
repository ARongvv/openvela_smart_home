# 节点设备模型（Device Model）与中枢（Hub）状态同步方案

> 状态：提案。本文定义现有 WebSocket Node gateway 的下一步演进：Node 在连接时描述其
> 所包含的设备对象，Hub 据此创建卡片并维护状态，而不是从工具名称推断设备类型。
>
> 适用范围：`packages/cagent_addons`、`demos/sensor_node` 与
> `demos/smart_home`。本文补充而不替代
> [multi-device-collaboration-plan.md](../plans/multi-device-collaboration-plan.md)。
> 后者定义长期的多协议 `device_service`；本文定义其第一个 Node adapter 的线协议与实现边界。

## 1. 目标与结论

当前 Node 的 `connect` 消息仅包含 Node 身份和命令元数据：

```text
node_id, display_name, platform, device_family, version
commands, toolMeta, auth token
```

这些信息足以注册 LLM 可见的远程工具，例如
`node_sensor_01_get_temperature` 和 `node_sensor_01_set_fan`。但不足以让 Hub 知道：
一个物理 Node 中有温度传感器和风扇两个设备对象、各自需要什么卡片，以及卡片如何读取状态。

本方案采用以下模型：

```text
Node connect 中的 Device Model  -> Hub 创建设备卡片
readState 命令结果               -> Hub 获取首次状态快照
node.telemetry 事件              -> Hub 持续更新已上报状态
Hub 展示注册表                   -> 房间、别名、图标、排序、隐藏状态
```

`Device Model` 描述相对稳定的物理事实。它不是实时遥测，也不是 Agent 工具定义。
设备模型由 Node 提供；用户展示偏好由 Hub 保存。

本方案保持现有 plain WebSocket 传输、Node 握手、共享 token 鉴权、动态远程工具注册和
cAGENT core 接口不变。新增内容是 Node `connect` 负载中的可选命名空间扩展，以及一个
Node 到 Hub 的 telemetry 事件。它不是 Matter 线协议，不能宣称为 Matter-compatible。

## 2. 参考模型

本方案分别借鉴 Home Assistant 与 Matter 的数据模型思想。

| 本项目 | Home Assistant 对应概念 | Matter 对应概念 | 含义 |
| --- | --- | --- | --- |
| Node | Device | Node | 一个已连接的物理节点或网关 |
| Node Device Model 条目 | Entity | Endpoint | 可独立展示或控制的对象 |
| `kind` | entity domain | Device Type | 宽泛设备类别 |
| `traits` | entity 支持的属性 | Cluster 与 FeatureMap | 精确的标准能力 |
| reported state | entity state/attributes | Attribute Report | 设备当前观测值 |
| `readState` / `setState` | service call | read/write/command | Hub 到 Node 的操作绑定 |
| Hub Node registry | device/entity registry | descriptor cache | 稳定运行时目录与展示偏好关联 |

Home Assistant 的关键启发是 Hub/UI 的边界：一台 Node 可以产生多个可展示的 Entity。
Matter 的关键启发是 `kind = light` 并不充分：仅开关灯、可调光灯、可调色温灯、RGB 灯和带
动态效果的灯都属于 light，但能力不同。

本方案借鉴上述数据模型，不引入 Matter 的 commissioning、Fabric、证书、TLV、IPv6、UDP 等
协议和运行时要求。

外部参考：

- [Home Assistant 架构](https://developers.home-assistant.io/docs/architecture_index/)
- [Home Assistant Entity 模型](https://developers.home-assistant.io/docs/core/entity/)
- [Matter 开源参考实现](https://github.com/project-chip/connectedhomeip)

## 3. 术语与所有权

### 3.1 Node、设备与卡片身份

```text
Node ID:       sensor-01
Device ID:     env
全局设备 ID:   sensor-01/env
连接代数:       connection_gen = 42
```

`node_id/device_id` 是稳定的应用层身份。`connection_gen` 仅是 gateway 的生命周期保护：
它用于阻止旧连接的迟到 disconnect 影响新连接。它不能持久化为设备身份，也不能用于关联
UI 偏好。

### 3.2 三类相互独立的数据

| 数据 | 所有者 | 示例 | 持久化 |
| --- | --- | --- | --- |
| Device Model | Node | `deviceId`、`kind`、trait、操作绑定 | 按需要缓存 |
| Reported state | Node，Hub 观测 | 温度、开关、风速 | 运行时状态影子；未来可选缓存 |
| 展示元数据 | Hub/用户 | 房间、别名、图标覆写、排序、隐藏 | `node_registry.json` |

Node 可以提供 `displayName` 等非权威提示。Hub 可以覆写它们，但不能修改 Node 声明的物理能力。

### 3.3 工具不是设备

命令是操作，不是设备对象。严禁从工具名或输入 schema 推断卡片，因为一个命令可能操作多个
设备，而且工具名没有稳定 UI 身份。已有 remote tool catalog 仍是 LLM 的执行视图；新增的
Node registry 才是 UI 和状态视图。

## 4. 设备模型线协议契约

### 4.1 位置与兼容性

保留现有 Node `connect` 字段，包括 `commands` 与 `toolMeta`。新的可选扩展放入旧 gateway
可安全忽略的命名空间：

```text
connect.params.extensions.smartHome
```

Device Model 有独立的 `schemaVersion`。只要它保持可选，就不需要提升 Node Protocol 版本。

| Node | Hub | 结果 |
| --- | --- | --- |
| 旧 Node | 新 Hub | 现有工具照常注册；不自动生成远程设备卡片 |
| 新 Node | 旧 Hub | 旧 Hub 忽略扩展；现有工具照常注册 |
| 新 Node | 新 Hub | 工具、Node registry、卡片、首次快照和 telemetry 均生效 |

若将来的版本把该扩展变成强制要求，必须协商一个新的 Node Protocol 版本。V1 有意保持可选。

### 4.2 V1 设备模型示例

```json
{
  "schemaVersion": 1,
  "devices": [
    {
      "deviceId": "env",
      "kind": "temperature_sensor",
      "displayName": "Temperature",
      "traits": [
        {
          "id": "temperature_measurement",
          "properties": {
            "temperature_c": {
              "type": "number",
              "unit": "celsius",
              "access": "read"
            }
          }
        }
      ],
      "commands": {
        "readState": "get_temperature"
      }
    },
    {
      "deviceId": "fan",
      "kind": "fan",
      "displayName": "Fan",
      "traits": [
        {
          "id": "on_off",
          "properties": {
            "on": {"type": "boolean", "access": "read_write"}
          }
        },
        {
          "id": "fan_control",
          "features": ["speed", "oscillation"],
          "properties": {
            "speed": {
              "type": "enum",
              "values": ["low", "medium", "high", "auto"],
              "access": "read_write"
            },
            "oscillation": {"type": "boolean", "access": "read_write"}
          }
        }
      ],
      "commands": {
        "readState": "get_fan_state",
        "setState": "set_fan"
      }
    }
  ]
}
```

完整 `connect` 负载仍须包含 `commands` 和 `toolMeta`。上例仅是
`extensions.smartHome` 的取值。

### 4.3 必填字段与校验

| 字段 | 规则 |
| --- | --- |
| `schemaVersion` | 必填，当前必须为 `1` |
| `devices` | 扩展存在时必填数组；非空；受 Kconfig 上限限制 |
| `deviceId` | 必填、稳定、合法标识符、在同一 Node 内唯一 |
| `kind` | 必填；可为已知字符串，未知但长度合法的值保留给通用卡片 |
| `traits[].id` | 必填，来自 V1 trait 词表；同一设备内不能重复 |
| `properties` | V1 仅允许受限的简单属性定义，不接收任意嵌套 JSON Schema |
| `commands.readState` / `setState` | 可分别省略；出现时必须引用 `connect.commands` 中已有命令 |
| `displayName` | 可选提示，受限 UTF-8 文本；Hub 可以覆写 |

gateway 必须拒绝畸形扩展、重复 `deviceId`、重复 trait、超大元数据以及引用不存在命令的
模型。gateway 不应仅因 `kind` 未识别而拒绝模型：Hub 应以通用设备卡片显示它。没有扩展的
合法旧 Node 仍然是合法 Node。

V1 必须显式定义并由编译期限制的容量，例如：

```text
CAGENT_ADDONS_MAX_NODE_DEVICES       8  /* 每 Node */
CAGENT_ADDONS_MAX_DEVICE_TRAITS      8  /* 每设备 */
CAGENT_ADDONS_MAX_DEVICE_PROPERTIES  8  /* 每 trait */
CAGENT_ADDONS_MAX_DEVICE_MODEL_BYTES 2048 /* 每 Node */
```

最终数值须与当前 `connect` 帧共同测量；该帧本身还带有命令 schema。encoder 必须拒绝超限输入，
不能静默截断描述符或名称。

### 4.4 V1 trait 词表

V1 采用受控的小型标准词表。Hub 为已知 trait 渲染专用控件，为未知 trait 提供安全的通用回退。

```text
temperature_measurement
humidity_measurement
on_off
level_control
color_control
fan_control
position_control
battery
```

`kind` 决定设备族外壳，例如 `light`、`fan`、`temperature_sensor`、
`humidity_sensor`、`cover` 或 `generic`。trait 决定实际控件：一个仅有 `on_off` 的灯只显示
开关；增加 `level_control` 后显示亮度滑块；`color_control` 根据 feature 启用色温或 RGB 控件。

Hub 不得从 trait 推导风险。命令风险仍由可信 Node gateway 和 remote-tool 注册路径确定。

## 5. 状态契约

### 5.1 统一状态包络

读取命令结果、成功控制命令结果和 telemetry 报告均采用相同形状：

```json
{
  "deviceId": "fan",
  "state": {
    "on": true,
    "speed": "auto",
    "oscillation": false
  }
}
```

属性名称必须由设备 trait 声明。Hub 将结果写入 reported-state shadow 前必须按 Device Model
校验。当前 `sensor_node` 返回扁平且命令专属的对象；MVP 可用少量 kind 专用适配器兼容，但
新的 Device Model Node 必须采用统一包络。

这项约定的价值是：无论状态来自 LLM 工具调用、面板手动控制还是 telemetry，Hub 都无需反向
解析某个工具私有的 JSON 格式即可刷新相应卡片。

### 5.2 注册后的首次拉取

gateway 鉴权并校验 Device Model 后，Hub 为每个设备创建 `SYNCING` registry 条目；凡声明
`commands.readState` 的设备均投递一次直接读取：

```text
Node connect
  -> gateway 按 connection_gen 保存模型
  -> Node registry worker 创建 sensor-01/env、sensor-01/fan
  -> LVGL 异步创建两张状态为 Syncing 的卡片
  -> registry worker 为每个设备调用 readState
  -> Node 执行本地命令并返回统一状态包络
  -> registry 写入 reported state，并刷新对应卡片
```

直接读取复用现有 Node `invoke`、pending request 和 deadline 机制。它不得构造虚假的用户消息，
也不得调用 `agent_run()`。gateway 应暴露一个有上限的应用层 direct-invoke API；该 API 使用
与 remote tool callback 相同的路由和 `connection_gen` 校验。

当前 `sensor_node` 除 `set_fan` 外还需要增加 `get_fan_state`。控制结果只会在 Hub 已执行
控制后才提供状态，无法建立 Node 首次连接时的风扇初始状态。

### 5.3 遥测（Telemetry）事件

Node 注册后，通过同一 WebSocket 连接上报完整状态快照：

```json
{
  "type": "event",
  "event": "node.telemetry",
  "params": {
    "sequence": 42,
    "reportedAtMs": 123456789,
    "devices": [
      {
        "deviceId": "env",
        "state": {"temperature_c": 29.1}
      },
      {
        "deviceId": "fan",
        "state": {"on": true, "speed": "auto", "oscillation": false}
      }
    ]
  }
}
```

V1 规则：

1. gateway 从已鉴权的 peer 推导 Node 身份。即便未来为诊断添加 `nodeId`，该字段也不能作为
   鉴权依据。
2. `sequence` 在一条连接内单调递增。重复或更小的报告丢弃；重连生成新的 `connection_gen`，
   并建立新的 sequence 域。
3. `devices` 中每个 `state` 都是该设备的完整快照，不是 JSON patch。这样可避免受限目标上
   含糊的合并语义。
4. Hub 使用本地 monotonic receive time 判断陈旧。`reportedAtMs` 仅用于诊断，因为 Node
   时钟可能不可信。
5. 报告必须受大小限制、按模型校验，并在 transport reader thread 外复制后再交给应用处理。
6. Node 在收到 `hello-ok` 后发送首次 telemetry；本地物理状态变化后立即上报；传感器状态
   周期性上报。Hub 配置 stale timeout，Node 无权降低该安全/可用性策略。

push 是正常路径；pull 是恢复路径。Hub 在注册、用户点击刷新、状态超时以及重试不确定控制前
发起拉取。

### 5.4 可用性状态

| Registry 状态 | 含义 | 卡片行为 |
| --- | --- | --- |
| `SYNCING` | 模型已接收，首次读取未完成 | 显示卡片和占位值 |
| `ONLINE` | 连接存在且报告/读取仍新鲜 | 正常显示并启用控制 |
| `STALE` | 仍连接，但在 TTL 内没有有效报告 | 显示旧值和 stale 标记；允许刷新 |
| `OFFLINE` | transport 已断开 | 保留卡片、禁用控制、显示最后状态 |
| `ERROR` | 模型或状态校验失败 | 保留诊断卡片，不发起控制 |

断连时，已有 catalog 生命周期会注销 LLM 远程工具；但不能删除 UI 设备条目。同一稳定全局 ID
重连后恢复条目。该边界避免 Wi-Fi 短暂中断时卡片闪烁，也不会丢失用户的展示偏好。

## 6. 中枢架构与线程模型

remote tool catalog 与 Node registry 责任不同，不能混为一体：

```text
WS reader thread
  -> caddons_node_gateway 解析 connect / invoke result / telemetry
  -> 校验并复制模型或报告
  -> catalog mutation queue              -> cAGENT registry worker
  -> Node registry event queue           -> smart_home Node registry worker
                                                -> LVGL async queue
                                                -> LVGL main thread
```

reader thread 不得调用 LVGL、执行慢设备逻辑、等待首次拉取，也不得修改 cAGENT registry。
已有 remote catalog mutation worker 继续在 `agent_mutex` 下串行执行 `agent_register_tool()`
和注销。新增 registry worker 独占 Node Device Model、reported state、freshness timestamp 和
direct read 请求。

registry 向 UI、Agent context 与未来 mobile API 提供不可变复制快照。它不得暴露 transport peer、
endpoint 凭据、tool callback 指针或可变 catalog 内部存储。

## 7. 工具、UI 与 Agent 交互

### 7.1 Agent 工具

`commands` 仍按现有行为注册成 cAGENT 远程工具：

```text
node_sensor_01_get_temperature  group_id = NODE
node_sensor_01_set_fan          group_id = NODE
```

Device Model 可以辅助远程 `category_id` 映射和丰富 UI 渲染，但它不能授予工具权限，也不能覆写
风险元数据。policy 仍基于可信来源 group、flags、精确规则和参数执行。

工具结果为统一状态包络时，smart_home adapter 同时把该状态应用到 Node registry。因此面板控制、
Agent 动作和 telemetry 最终收敛到同一个 reported-state shadow。

### 7.2 LVGL Panel

Panel 构建合并后的只读卡片视图：

```text
本地 smart_home_state_t 设备
  + Node registry 设备快照
  = Panel card list
```

已知 `kind + trait` 组合使用专用卡片与控件。未知 kind 或 trait 使用通用卡片，显示名称、可用性、
最后更新时间、可展示的原始状态和刷新入口。UI 不能只根据远程 schema 生成任意调用；仅对已识别、
已校验的 trait 与命令绑定启用控制。

Node 提供的 `displayName` 只是回退值。`node_registry.json` 可以将 `sensor-01/fan` 映射为用户
看到的 `Bedroom Circulator`，并保存房间、排序和图标覆写。

### 7.3 上下文与手机 API

context provider 和未来 mobile API 使用 registry 快照，不使用原始工具元数据。紧凑上下文可以
包含可用性和已上报状态：

```json
{
  "id": "sensor-01/fan",
  "kind": "fan",
  "availability": "online",
  "reported": {"on": true, "speed": "auto"}
}
```

其中不得包含 token、URL、`connection_gen`、未脱敏错误 body 或无边界 telemetry。

## 8. 持久化

未来通过 `smart_home_config_store` 管理一个非敏感文件：

```text
/data/smart_home/node_registry.json
```

该文件只保存 Hub 拥有的展示元数据，以稳定全局 ID 为键：

```json
{
  "version": 1,
  "devices": {
    "sensor-01/env": {
      "name": "Bedroom Temperature",
      "room": "bedroom",
      "icon": "temperature",
      "hidden": false
    },
    "sensor-01/fan": {
      "name": "Bedroom Fan",
      "room": "bedroom",
      "icon": "fan",
      "hidden": false
    }
  }
}
```

该文件不得保存共享 token、endpoint 凭据、peer 地址、`connection_gen`、MCP session 或权威
Node 状态。是否缓存最后 Device Model/state 供离线展示，留待后续明确 stale 语义后决定；实现
“Node 上线即建卡”不依赖该缓存。

## 9. 实施计划

### 阶段 0：冻结契约与测试

1. 固化本文协议，并补充 `connect`/telemetry golden fixture。
2. 在 `cagent_addons` 头文件冻结 V1 词表、上限与错误处理规则。
3. 在开始 UI 工作前覆盖新旧 Node 与 Hub 的兼容组合。

### 阶段 1：设备模型与自动卡片

1. 扩展 `caddons_node_connect_t` 及其 encode/parse 函数，处理有上限的
   `extensions.smartHome` 负载或等价的有上限通用描述结构。addon 保持通用：只负责
   transport 级上限校验并向应用转交复制后的描述符。
2. gateway 增加 descriptor/connection callback 或复制型 list API；它必须区分 Device Model
   变化和 remote-tool catalog mutation。
3. 新增 `smart_home_node_registry.c/.h`；在单一应用 worker 中消费描述符事件并创建
   `SYNCING` 条目。
4. 更新 `sensor_node`，按 profile 发布 `env` 和 `fan` 描述符。
5. 更新 `smart_home_lvgl_panel.c`，渲染只读远程卡片；不修改本地设备状态表达。

### 阶段 2：状态快照与基础控制

1. 暴露有上限的 gateway direct-invoke API，共享当前 deadline、pending 与
   `connection_gen` 校验。
2. 为 `sensor_node` 增加 `get_fan_state` 和统一状态包络。
3. 注册后排队执行 readState，并支持显式刷新。
4. 将已识别 trait 映射为 Panel 控件；把已确认的命令响应写入 reported-state shadow。

### 阶段 3：遥测、陈旧与离线处理

1. 增加 `node.telemetry` 解析和 Node client 安全 publish 能力。
2. `sensor_node` 对传感器周期上报，对控制后和物理变化立即上报。
3. 实现报告 sequence 校验、按 kind 配置 stale timeout 与断线保卡。
4. 仅通过 LVGL async 路径刷新 UI；增加可用性与最后更新时间显示。

### 阶段 4：用户展示偏好与服务收敛

1. 通过现有 config-store writer 加载/保存 `node_registry.json`。
2. 增加房间、名称、图标、隐藏编辑，以及重连时的偏好重新关联。
3. 将 Node registry 快照提供给 context provider 和 mobile API。
4. 后续将 registry 映射到多设备协作方案中的 `device_service`，而不是永久保留 Node 专属 UI
   逻辑。

## 10. 预期修改文件

| 区域 | 文件 | 修改内容 |
| --- | --- | --- |
| Node 协议 | `packages/cagent_addons/include/cagent_addons/node_proto.h`、`src/node/node_proto.c` | 解析/编码受限 Device Model 扩展与 telemetry 帧辅助函数 |
| Node client | `include/cagent_addons/node_client.h`、`src/node/node_client.c` | connect 时提供模型；安全发布 telemetry |
| Gateway | `include/cagent_addons/node_gateway.h`、`src/node/node_gateway.c` | 保存/复制描述符、direct invoke、descriptor/telemetry callback |
| Addon 测试 | `packages/cagent_addons/tests/test_node_*.c` | 新旧帧、非法模型、invoke、sequence、重连测试 |
| Node demo | `demos/sensor_node/src/sensor_node_app.c`、`sensor_node_tools.c`、`sensor_node_device.c` | 构造描述符、`get_fan_state`、统一状态与 telemetry producer |
| Hub adapter | `demos/smart_home/src/addons/smart_home_node_gateway.c/.h` | gateway 事件桥接到应用队列 |
| Hub registry | 新增 `demos/smart_home/src/node/smart_home_node_registry.c/.h` | 状态影子、快照、stale/offline、direct read |
| LVGL | `demos/smart_home/src/ui/lvgl/smart_home_lvgl_panel.c/.h` | 合并本地/远程卡片与异步刷新 |
| 配置 | `demos/smart_home/config/node_registry.example.json`、config-store 文件 | 展示偏好持久化 |
| 构建 | smart_home、sensor_node 的 `CMakeLists.txt`、`Makefile`、`Kconfig` | 新源码与容量上限 |

协议层不得包含 LVGL 头文件或 smart_home 的设备种类；smart_home registry 不得访问原始
WebSocket peer。这些边界使未来 MQTT 或 Matter adapter 能填充同一 registry 模型。

## 11. 验收矩阵

| 场景 | 预期结果 |
| --- | --- |
| 旧 Node 连接 | 工具按现有方式注册；没有远程卡片；不崩溃 |
| 新 Node 连接 | 每个合法描述符创建一个稳定全局 ID 的 `SYNCING` 卡片 |
| 重复、超限或畸形描述符 | 按冻结策略拒绝 Node 或描述符；不会产生不安全的半成品 registry 条目 |
| readState 成功 | 卡片变为 `ONLINE`，显示校验后的 reported state |
| `get_fan_state` 返回统一包络 | 无需先控制风扇，卡片即可显示开关和风速 |
| telemetry 更新温度 | 只刷新匹配卡片；sequence 倒退被忽略 |
| 本地风扇动作 | 返回状态和/或 telemetry 确认面板状态 |
| Agent 调用 `set_fan` | 走正常工具 policy；确认结果更新同一张卡片 |
| Node 断连 | Node 工具注销；卡片保留为 `OFFLINE`；用户元数据保留 |
| 相同 Node/device ID 重连 | 卡片与 Hub 别名恢复；旧连接不能删除新状态 |
| 未知 kind/trait | 显示通用且非危险的卡片；不猜测控制命令 |

## 12. 非目标

V1 不实现 Matter commissioning 或认证，不实现从任意 JSON Schema 自动生成控制表单，不允许
厂商自定义 trait 直接执行，不实现跨 Node 分布式事务，不持久化权威远程状态，也不允许 Device
Model 自动授予 policy 权限。这些问题分别属于应用 policy、`device_service` 和未来 adapter 的
职责。
