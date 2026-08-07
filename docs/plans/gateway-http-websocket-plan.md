# 手机 App 直连 Gateway 的 HTTP/WebSocket 方案

> 状态：草案
>
> 适用范围：手机 App 先通过 `HTTP + WebSocket` 直接连接设备端 gateway，
> 用于本地局域网控制、联调和第一版产品验证。它不替代云端方案，后续可以再
> 在 gateway 上叠加云桥接或 MQTT 转发。

## 1. 目标

这个方案的目标很单纯：让手机 App 成为 gateway 的上位机，直接拿到设备状态，
并把控制意图实时下发到 gateway。App 负责界面和交互，gateway 负责设备状态、
执行确认和权限边界。

适合的场景：

- 局域网内的智能家居控制
- 竞赛或 MVP 阶段的快速验证
- 需要像 LVGL 面板一样高频刷新状态，但不想先引入 broker 和完整云后端

不适合的场景：

- App 必须在公网随时访问 gateway
- 多家庭、多租户、复杂权限体系
- 大规模设备、强消息解耦、长期离线消息堆积

## 2. 总体架构

```text
手机 App
  ├─ HTTP: 登录、快照、命令、场景、历史
  └─ WebSocket: 状态推送、执行回执、告警、心跳
        │
        ▼
gateway / device_service
  ├─ 设备状态唯一来源
  ├─ 命令执行与确认
  ├─ 事件缓存与版本号
  └─ 设备驱动 / LVGL / cAGENT / Node 转发
```

建议把 gateway 看成“设备控制面”，不要把它当成 App 的简单代理。App 不直接感知
底层驱动、Node 或 cAGENT 的内部结构，只消费统一的数据模型。

## 3. HTTP 和 WebSocket 的职责划分

### 3.1 HTTP 负责什么

HTTP 适合做低频、确定性、可重试的事情：

- 首次进入页面时拉取全量快照
- 登录、鉴权、配网、设备绑定
- 查询设备列表、场景列表、运行历史
- 下发一次性命令
- 读取单次结果或单次 run 的最终状态
- OTA、重启、恢复出厂这类一次性操作

HTTP 的特点是请求与响应边界清晰，方便调试，也方便做幂等处理。

### 3.2 WebSocket 负责什么

WebSocket 适合做持续连接、实时推送的事情：

- 设备状态变化推送
- 命令执行中的阶段性回执
- 传感器数据流
- 在线 / 离线 / 重连状态
- 告警、事件、场景运行进度

WebSocket 不是用来替代所有接口的，而是用来减少轮询，并让 App 的界面和 gateway
状态保持同步。

## 4. 推荐接口

### 4.1 HTTP API

| 方法 | 路径 | 作用 |
| --- | --- | --- |
| `GET` | `/v1/home/snapshot` | 获取全量快照 |
| `POST` | `/v1/commands` | 下发设备命令 |
| `POST` | `/v1/scenes/{sceneId}/runs` | 运行场景 |
| `GET` | `/v1/runs/{runId}` | 查询某次执行结果 |
| `GET` | `/v1/devices/{deviceId}` | 查询单设备详情 |
| `GET` | `/v1/history` | 查询历史记录 |

### 4.2 WebSocket 消息

建议统一走一个连接，比如 `/v1/events`：

- `snapshot`：全量快照
- `device_state_changed`：单设备状态变化
- `command_accepted`：命令已接收
- `command_done`：命令完成
- `scene_progress`：场景执行进度
- `error`：错误或拒绝原因
- `ping` / `pong`：心跳

所有消息都应包含：

- `revision`：状态版本号
- `eventId`：事件唯一 ID
- `occurredAt`：时间戳
- `requestId` 或 `runId`：关联一次操作

## 5. 数据模型

建议 gateway 对外只暴露稳定的业务模型，不暴露底层工具名。

核心对象可以是：

- `device`：设备基本信息、房间、在线状态、能力集
- `state`：设备当前状态
- `command`：一次控制请求
- `run`：一次场景或 AI 指令执行
- `event`：状态变化或执行过程中的事件

App 侧应先加载快照，再靠 `revision` 和事件流增量刷新，不要靠高频轮询。

## 6. 关键规则

1. 命令必须幂等，`requestId` 不能重复执行两次。
2. 设备状态以 gateway 的确认结果为准，不以 App 点击结果为准。
3. App 重连后先补快照，再补事件，不能直接猜测最终状态。
4. 业务上报和控制回执要分开，别把“收到命令”和“命令成功”混成一个状态。
5. WebSocket 断开时，App 退回离线快照模式，控制入口要明确禁用或降级。

## 7. 安全建议

- 局域网直连也要做 token 鉴权，不要默认开放明文接口
- 如果以后接云，优先把 TLS 和鉴权方式前置设计好
- App 不保存设备侧内部密钥，只保存会话 token 或配对凭据
- gateway 对外只暴露必要接口，不直接暴露 cAGENT、Node 或驱动层 RPC

## 8. 适合的落地顺序

### P0

- App 通过 HTTP 拉快照
- WebSocket 推状态和回执
- gateway 提供最小设备模型和命令模型

### P1

- 加入历史记录、场景执行、离线缓存
- 增加命令幂等和重连补偿

### P2

- 如果需要远程访问，再加云桥接或 MQTT 转发
- App 仍保持 HTTP/WebSocket 这一套对外 contract 不变

## 9. 结论

如果你的第一目标是让手机 App 先跑起来，并且像 LVGL 面板一样实时反映 gateway 状态，
那么 `HTTP + WebSocket` 是合适的第一选择。它比一上来引入 MQTT 更简单，也更容易把
“页面交互、状态同步、执行确认”三件事先做对。

## 10. 需要增加和修改的文件

下面按“本仓库需要改什么”来列，便于后续拆任务。

### 10.1 gateway 侧核心文件

| 文件 | 变更方向 |
| --- | --- |
| `demos/smart_home/src/device/smart_home_device.c` | 抽出或增强 `device_service`，把状态查询、命令执行、场景运行和事件发布收口到这里 |
| `demos/smart_home/src/device/smart_home_device.h` | 补充 `device_service` 对外接口定义 |
| `demos/smart_home/src/addons/smart_home_node_gateway.c` | 如果继续保留 Node 通道，可让它复用同一套设备状态和事件总线 |
| `demos/smart_home/src/addons/smart_home_node_gateway.h` | 同步扩展 gateway 生命周期接口 |
| `demos/smart_home/src/app/smart_home_main.c` | 在启动/关闭路径里挂载 HTTP/WebSocket gateway |

### 10.2 新增的 HTTP/WebSocket 网关文件

如果不想把 HTTP/WS 逻辑塞进现有 Node gateway，建议新增一组文件：

| 文件 | 作用 |
| --- | --- |
| `demos/smart_home/src/addons/smart_home_http_gateway.c` | HTTP 路由、WebSocket 连接、心跳、事件推送 |
| `demos/smart_home/src/addons/smart_home_http_gateway.h` | gateway 启停、订阅、命令入口 |

### 10.3 状态同步与 UI 文件

| 文件 | 变更方向 |
| --- | --- |
| `demos/smart_home/src/agent/smart_home_agent.c` | 让 Agent 也走同一份设备状态源，避免和 App 状态分叉 |
| `demos/smart_home/src/ui/lvgl/smart_home_lvgl_agent.c` | 订阅 gateway 事件，刷新页面状态和执行结果 |
| `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c` | 显示 gateway 在线状态、连接地址、重连状态 |
| `demos/smart_home/src/ui/smart_home_ui.c` | 如果要保留非 LVGL 入口，也从同一状态源取数据 |

### 10.4 配置与构建文件

| 文件 | 变更方向 |
| --- | --- |
| `demos/smart_home/src/config/smart_home_config*.c/h` | 保存 gateway 地址、token、局域网模式、端口等配置 |
| `demos/smart_home/src/config/smart_home_backends.c/h` | 如果要切换本地 / 云端 / 网关模式，这里做 backend 选择 |
| `board/esp32s3-box-3/configs/smart_home/defconfig` | 需要时补网络、TLS、WebSocket、HTTP 相关配置 |
| `demos/smart_home/Make.defs` 或对应 `Makefile` | 新增 HTTP/WS gateway 源文件后，把它加入构建 |

### 10.5 手机 App 工程

如果 App 是独立仓库，还需要对应补这些目录，不在当前固件仓库里：

- `lib/api/`：HTTP client、WebSocket client、DTO
- `features/home/`：首页和控制弹窗
- `features/chat/`：如果还保留 AI 对话入口
- `features/settings/`：连接状态和只读信息
- `state/`：快照、事件流、重连状态

### 10.6 推荐拆分顺序

1. 先落 `device_service`，让状态和命令只有一个事实来源。
2. 再加 HTTP 快照和命令接口。
3. 再加 WebSocket 事件推送和重连补偿。
4. 最后再决定是否保留 Node / MQTT / 云桥接。

## 11. AI Chat 也要统一

AI 对话不应该按入口分裂成三套逻辑。`LVGL`、`console` 和手机 App 都应该进入同一条
会话处理路径，区别只在“输入怎么进来”和“结果怎么回去”。

### 11.1 统一路径

```text
LVGL / console / App
        │
        ▼
smart_home_agent
        │
        ▼
同一套 cAGENT 会话 / policy / tools / device_service
        │
        ▼
统一的 runId、requestId、事件流和审计日志
```

### 11.2 统一后各入口的分工

| 入口 | 负责什么 | 不负责什么 |
| --- | --- | --- |
| LVGL | 本地面板交互、即时反馈、可视化时间线 | 自己维护一套独立会话状态 |
| console | 调试输入、命令行测试、回归验证 | 绕过 policy 或绕过 device_service |
| 手机 App | 远程输入、远程展示、重连恢复 | 直接调用底层 tool 或驱动 |

### 11.3 为什么必须统一

1. 同一条 policy 才能保证权限一致。
2. 同一份设备状态才不会出现 UI 和 AI 结论不一致。
3. 同一套审计事件才方便回放和排障。
4. 同一份 runId / requestId 才能把 HTTP、WebSocket、LVGL 和 console 的行为串起来。

### 11.4 代码落点

如果后续拆文件，AI Chat 的统一入口应该收敛到 `demos/smart_home/src/agent/smart_home_agent.c`
和 `demos/smart_home/src/ui/lvgl/smart_home_lvgl_agent.c` 这一条路径上；App 端只负责把
用户文本送到 gateway，再等同一份结果和事件流回推。
