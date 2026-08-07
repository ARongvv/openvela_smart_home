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

| 方法     | 路径                          | 作用       |
| ------ | --------------------------- | -------- |
| `GET`  | `/v1/home/snapshot`         | 获取全量快照   |
| `POST` | `/v1/commands`              | 下发设备命令   |
| `POST` | `/v1/scenes/{sceneId}/runs` | 运行场景     |
| `GET`  | `/v1/runs/{runId}`          | 查询某次执行结果 |
| `GET`  | `/v1/devices/{deviceId}`    | 查询单设备详情  |
| `GET`  | `/v1/history`               | 查询历史记录   |
| `POST` | `/v1/conversations/{conversationId}/messages` | 提交 AI 指令 |

其中 AI 消息路由只把用户文本送入统一的 `smart_home_agent` 入口，不暴露
cAGENT、Tool、Node 或驱动层 RPC。请求体为 `requestId`、`text`，响应至少返回
`status`、`requestId` 和可选 `runId`。命令、场景和 AI 消息均以 `status=accepted`
表示已接收，实际执行结果必须后续由 WebSocket 的完成事件或 `GET /v1/runs/{runId}`
确认。

### 4.2 WebSocket 消息

建议统一走一个连接，比如 `/v1/events`：

- `snapshot`：全量快照
- `device_state_changed`：单设备状态变化
- `command_accepted`：命令已接收
- `command_done`：命令完成
- `scene_progress`：场景执行进度
- `agent_run_started`：AI 指令已进入统一 Agent 执行路径
- `agent_message`：面向用户的最终或阶段性回复
- `agent_action`：面向用户的工具动作摘要
- `agent_done` / `agent_failed`：AI 指令最终结果
- `error`：错误或拒绝原因
- `ping` / `pong`：心跳

所有消息都应包含：

- `revision`：状态版本号
- `eventId`：事件唯一 ID
- `occurredAt`：时间戳
- `requestId` 或 `runId`：关联一次操作

WebSocket 事件使用固定 envelope：上述公共字段位于顶层，业务内容统一放在
`data` 对象。`snapshot` 的 `data` 为完整快照或 `{ "snapshot": <完整快照> }`；
`device_state_changed` 的 `data` 至少包含完整 `device`，或包含 `deviceId` 与
部分 `state`。这样 App 可以先通过快照建立状态，再按 `revision` 应用增量。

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

| 文件                                                      | 变更方向                                             |
| ------------------------------------------------------- | ------------------------------------------------ |
| `demos/smart_home/src/device/smart_home_device.c`       | 抽出或增强 `device_service`，把状态查询、命令执行、场景运行和事件发布收口到这里 |
| `demos/smart_home/src/device/smart_home_device.h`       | 补充 `device_service` 对外接口定义                       |
| `demos/smart_home/src/addons/smart_home_node_gateway.c` | 如果继续保留 Node 通道，可让它复用同一套设备状态和事件总线                 |
| `demos/smart_home/src/addons/smart_home_node_gateway.h` | 同步扩展 gateway 生命周期接口                              |
| `demos/smart_home/src/app/smart_home_main.c`            | 在启动/关闭路径里挂载 HTTP/WebSocket gateway               |

### 10.2 新增的 HTTP/WebSocket 网关文件

如果不想把 HTTP/WS 逻辑塞进现有 Node gateway，建议新增一组文件：

| 文件                                                      | 作用                           |
| ------------------------------------------------------- | ---------------------------- |
| `demos/smart_home/src/addons/smart_home_http_gateway.c` | HTTP 路由、WebSocket 连接、心跳、事件推送 |
| `demos/smart_home/src/addons/smart_home_http_gateway.h` | gateway 启停、订阅、命令入口           |

### 10.3 状态同步与 UI 文件

| 文件                                                        | 变更方向                            |
| --------------------------------------------------------- | ------------------------------- |
| `demos/smart_home/src/agent/smart_home_agent.c`           | 让 Agent 也走同一份设备状态源，避免和 App 状态分叉 |
| `demos/smart_home/src/ui/lvgl/smart_home_lvgl_agent.c`    | 订阅 gateway 事件，刷新页面状态和执行结果       |
| `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c` | 显示 gateway 在线状态、连接地址、重连状态       |
| `demos/smart_home/src/ui/smart_home_ui.c`                 | 如果要保留非 LVGL 入口，也从同一状态源取数据       |

### 10.4 配置与构建文件

| 文件                                                    | 变更方向                               |
| ----------------------------------------------------- | ---------------------------------- |
| `demos/smart_home/src/config/smart_home_config*.c/h`  | 保存 gateway 地址、token、局域网模式、端口等配置    |
| `demos/smart_home/src/config/smart_home_backends.c/h` | 如果要切换本地 / 云端 / 网关模式，这里做 backend 选择 |
| `board/esp32s3-box-3/configs/smart_home/defconfig`    | 需要时补网络、TLS、WebSocket、HTTP 相关配置     |
| `demos/smart_home/Make.defs` 或对应 `Makefile`           | 新增 HTTP/WS gateway 源文件后，把它加入构建     |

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

| 入口      | 负责什么               | 不负责什么                         |
| ------- | ------------------ | ----------------------------- |
| LVGL    | 本地面板交互、即时反馈、可视化时间线 | 自己维护一套独立会话状态                  |
| console | 调试输入、命令行测试、回归验证    | 绕过 policy 或绕过 device\_service |
| 手机 App  | 远程输入、远程展示、重连恢复     | 直接调用底层 tool 或驱动               |

### 11.3 为什么必须统一

1. 同一条 policy 才能保证权限一致。
2. 同一份设备状态才不会出现 UI 和 AI 结论不一致。
3. 同一套审计事件才方便回放和排障。
4. 同一份 runId / requestId 才能把 HTTP、WebSocket、LVGL 和 console 的行为串起来。

### 11.4 代码落点

如果后续拆文件，AI Chat 的统一入口应该收敛到 `demos/smart_home/src/agent/smart_home_agent.c`
和 `demos/smart_home/src/ui/lvgl/smart_home_lvgl_agent.c` 这一条路径上；App 端只负责把
用户文本送到 gateway，再等同一份结果和事件流回推。

## 12. 可以继续优化的地方

这份方案已经够做第一版，但如果按 AIoT 和嵌入式的实际约束再往前推，还可以继续收紧。

### 12.1 `device_service` 再收紧一点

`device_service` 不只负责“提供接口”，还应该是唯一状态源，至少持有三类信息：

- 当前设备状态
- 待执行命令队列
- 事件序列号和重放游标

这样 App、LVGL、console 看到的都是同一份事实，不会各自猜状态。

### 12.2 用“快照 + 增量事件”而不是全量刷新

HTTP 负责首屏快照和断线补齐，WebSocket 负责增量事件和状态变化。
消息里建议固定带：

- `revision`
- `eventId`
- `correlationId`
- `source`

这样断线重连、回放和排障会简单很多。

### 12.3 命令语义要拆开

至少区分三种结果：

- `accepted`
- `executed`
- `failed`

不要把“收到命令”和“真的做成了”混成一个状态。

### 12.4 传输层先简单，后优化

第一版用 JSON 就够了。等真的遇到带宽或 CPU 压力，再考虑 CBOR、压缩或二进制协议。
嵌入式项目里，过早上复杂编码通常只会把调试成本抬高。

### 12.5 连接管理要像设备，不像网页

建议默认做成：

- 单连接
- 心跳
- 指数退避重连
- 离线快照兜底
- 命令幂等去重

这是手机 App 和 gateway 稳不稳的分水岭。

### 12.6 AI Chat 继续共用同一条路径

聊天入口可以有多个，但最后都要进同一个 `smart_home_agent`，并且共享同一套 `policy + device_service`。
不要让 LVGL、console、App 各自维护一套会话状态。

### 12.7 后续演进顺序

1. 先把 `device_service` 做成唯一事实来源。
2. 再把 `revision + event` 增量同步跑稳。
3. 再把命令结果拆成 `accepted / executed / failed`。
4. 最后再考虑 MQTT、云桥接或更重的协议封装。

## 13. 实施步骤与细节

下面按实施顺序拆成 5 步。每一步都尽量保持可独立验证，避免一次性改太多。

### 13.1 第一步：收口业务模型

目标是先把“状态、命令、事件”统一到一层业务服务里。

建议修改：

- `demos/smart_home/src/device/smart_home_device.c`
- `demos/smart_home/src/device/smart_home_device.h`
- `demos/smart_home/src/agent/smart_home_agent.c`
- `demos/smart_home/src/ui/lvgl/smart_home_lvgl_agent.c`

要做的事：

1. 定义 `device_service`，至少包含 `query_snapshot()`、`apply_command()`、`run_scene()`、`append_event()`。
2. 把当前分散在 LVGL、Agent 和其它入口里的状态读写全部收回到这个服务。
3. 给状态加 `revision`，给命令加 `requestId`，给执行过程加 `runId`。
4. 让所有入口都只依赖这一个服务，不再直接改底层状态结构。

验收方式：

- LVGL、console、App 读到的状态一致。
- 同一个命令从多个入口重复提交时，不会执行两次。

### 13.2 第二步：补 HTTP 快照和命令接口

建议新增：

- `demos/smart_home/src/addons/smart_home_http_gateway.c`
- `demos/smart_home/src/addons/smart_home_http_gateway.h`

要做的事：

1. 提供 `GET /v1/home/snapshot`，返回全量状态、版本号和时间戳。
2. 提供 `POST /v1/commands`，接收设备控制命令。
3. 提供 `POST /v1/scenes/{sceneId}/runs`，运行场景。
4. 提供 `GET /v1/runs/{runId}`，重连后补结果。
5. 给每个命令做幂等缓存，重复 `requestId` 返回同一结果。

实现细节：

- 先用 JSON，不要一开始就引入复杂二进制编码。
- 输入参数先做 schema 校验，再进 `device_service`。
- 返回结果里同时带 `accepted` 与最终执行状态。

验收方式：

- App 能拉到完整快照。
- App 能发命令并收到结构化响应。

### 13.3 第三步：补 WebSocket 事件流

建议复用同一个 gateway 连接，挂 `/v1/events`。

要做的事：

1. 支持长连接和心跳。
2. 支持 `snapshot`、`device_state_changed`、`command_accepted`、`command_done`、`error` 等事件。
3. 每条事件都带 `revision` 和 `correlationId`。
4. 断线后允许按 `revision` 续传；如果版本对不上，则回退全量快照。

实现细节：

- 事件队列必须有上限，不能无限堆积。
- 只保留用户可见事件，不推内部推理细节。
- WebSocket 的职责是增量推送，不是替代全部接口。

验收方式：

- 页面状态变化能在 1 个事件周期内推到 App。
- 断线重连后，App 能自动恢复到最新状态。

### 13.4 第四步：统一 AI Chat 入口

建议继续收敛到：

- `demos/smart_home/src/agent/smart_home_agent.c`
- `demos/smart_home/src/ui/lvgl/smart_home_lvgl_agent.c`

要做的事：

1. LVGL、console 和 App 的文本输入都进入同一条会话路径。
2. 同一套 `policy + device_service + tools` 处理所有入口。
3. 为每次对话生成统一的 `runId`，便于回放和时间线展示。
4. 事件流里区分“用户输入”“命令执行”“设备确认”和“最终回复”。

实现细节：

- 不允许 App 直接调用底层 tool。
- 不允许 console 走一套捷径绕过 policy。
- 只共享执行路径，不共享前端形态。

验收方式：

- 同一条 AI 指令，从 LVGL、console 和 App 进入后，最终执行结果一致。
- 三个入口看到的 runId 和审计事件可对齐。

### 13.5 第五步：补安全、持久化和 App 侧适配

建议修改：

- `demos/smart_home/src/config/smart_home_config*.c/h`
- `demos/smart_home/src/config/smart_home_backends.c/h`
- `board/esp32s3-box-3/configs/smart_home/defconfig`

App 侧则补：

- `lib/api/`：HTTP / WebSocket client
- `state/`：snapshot、revision、重连状态
- `features/home/`：首页和控制弹窗
- `features/chat/`：AI 对话入口

要做的事：

1. 保存 gateway 地址、token、局域网模式和端口。
2. 如果是局域网直连，也要有鉴权，不要裸开接口。
3. 如果以后上云，优先保留同一套 contract，不改 App 的核心数据模型。
4. App 需要把离线快照、重连补偿和命令去重做完整。

验收方式：

- 未授权请求被拒绝。
- 断网后 App 明确进入离线状态，不会伪造成功。
- 重连后恢复到最新快照并继续收增量事件。

## 14. 核心函数定义与职责

下面给出建议的函数边界和简要逻辑。它们不一定已经存在，但后续实现最好按这个职责切。

### 14.1 `device_service`

```c
int smart_home_device_service_query_snapshot(smart_home_device_snapshot_t *snapshot);
int smart_home_device_service_apply_command(const smart_home_command_t *cmd,
                                            smart_home_command_result_t *result);
int smart_home_device_service_run_scene(const char *scene_id,
                                        smart_home_run_result_t *result);
int smart_home_device_service_append_event(const smart_home_event_t *event);
```

简要逻辑：

- `query_snapshot()`：读取当前业务状态，填充快照和 `revision`。
- `apply_command()`：校验参数和 policy，执行命令，更新状态，生成回执。
- `run_scene()`：按预设步骤批量执行命令，并生成单独的 `runId`。
- `append_event()`：把状态变化写入事件序列，并通知 HTTP/WebSocket 层。

### 14.2 HTTP / WebSocket gateway

```c
int smart_home_http_gateway_start(smart_home_http_gateway_t **gateway,
                                  const smart_home_http_gateway_cfg_t *cfg);
void smart_home_http_gateway_stop(smart_home_http_gateway_t **gateway);
```

简要逻辑：

- `start()`：绑定端口、初始化路由、开启 WebSocket 会话管理。
- `stop()`：关闭连接、释放缓冲区、停止事件推送。

建议内部再拆出这些处理函数：

```c
int smart_home_http_handle_snapshot(...);
int smart_home_http_handle_command(...);
int smart_home_http_handle_scene_run(...);
int smart_home_ws_publish_event(...);
```

- `handle_snapshot()`：返回全量快照。
- `handle_command()`：接收命令、幂等校验、调用 `device_service`。
- `handle_scene_run()`：触发场景运行并返回 `runId`。
- `publish_event()`：把状态变化推送到所有在线 WebSocket 客户端。

### 14.3 AI 会话入口

```c
int smart_home_agent_run_text(smart_home_agent_app_t *app,
                              const char *text,
                              smart_home_run_result_t *result);
```

简要逻辑：

- 构建统一上下文。
- 进入同一套 `policy + tools + device_service`。
- 生成可回放的 `runId` 和用户可见摘要。

### 14.4 LVGL 事件回写

```c
void smart_home_lvgl_agent_on_event(const smart_home_event_t *event);
```

简要逻辑：

- 只接收业务事件，不碰底层执行。
- 在 LVGL 线程里刷新状态、时间线和执行结果。
- 避免从非 LVGL 线程直接操作控件。

## 15. tools 和 skills 的可见性

如果产品希望把 tools 和 skills 显示给用户，建议做成“透明层”，而不是把内部 schema
原样暴露给前端。

### 15.1 该显示什么

用户可见的信息应当是：

- skill / tool 的名称
- 简短说明
- 来源(本地 / Node / MCP / 设备内置)
- 是否启用
- 一次 run 中实际用了哪些 skill / tool
- 每一步的结果、耗时和错误摘要

不建议显示：

- 原始 prompt
- token
- API key / token / 证书
- 完整 JSON Schema
- 内部推理链

### 15.2 建议增加的接口

```text
GET /v1/catalog/tools
GET /v1/catalog/skills
GET /v1/runs/{runId}/trace
```

这些接口只读，主要给 App 侧做可视化和审计。

### 15.3 返回内容建议

`catalog` 返回：

- `id`
- `name`
- `description`
- `source`
- `enabled`
- `visible`

`trace` 返回：

- `runId`
- `steps[]`
- `stepType`：skill / tool / policy / device
- `status`
- `summary`
- `durationMs`
- `correlationId`

### 15.4 UI 展示建议

App 端建议分两层：

1. 默认只显示摘要卡片，例如“查询天气”“打开客厅灯”“已完成”。
2. 高级模式里再展开看 skill / tool 的详细 trace。

这样既保留透明度，也不会把普通用户界面做成调试面板。

### 15.5 和现有快照 / 事件流的关系

- `snapshot` 负责当前态。
- `events` 负责增量变化。
- `trace` 负责一次 run 的可读过程。

三者职责分开，App 侧就不会把“当前状态”“实时事件”“单次对话过程”混成一类数据。

## 16. Kconfig 设计建议

手机 App 连接能力适合做成 Kconfig 开关，这样可以在板级配置里按需开启；但端口、地址、
token、证书这些运行时敏感信息，仍然应该走配置文件或启动参数，不要硬编码进 Kconfig。

### 16.1 建议的符号

```kconfig
config SMART_HOME_APP_BRIDGE
    bool "Mobile app HTTP/WebSocket bridge"
    default n
    help
      Enable a local HTTP/WebSocket bridge for the mobile companion app.

if SMART_HOME_APP_BRIDGE

config SMART_HOME_APP_BRIDGE_BIND_HOST
    string "App bridge bind address"
    default "0.0.0.0"

config SMART_HOME_APP_BRIDGE_PORT
    int "App bridge port"
    default 8080
    range 1 65535

config SMART_HOME_APP_BRIDGE_TLS
    bool "Enable TLS for app bridge"
    default y

config SMART_HOME_APP_BRIDGE_TRACE_VISIBLE
    bool "Expose tools/skills trace to app"
    default y

endif
```

### 16.2 设计原则

1. `SMART_HOME_APP_BRIDGE` 只控制“编不编这条能力”。
2. `BIND_HOST` / `PORT` 这类是默认值，不是最终密钥。
3. trace 是否可见要单独开关，方便区分产品模式和调试模式。
4. 如果以后接云，App 侧 contract 不变，只换 gateway 后面的实现。

### 16.3 落点

建议把这个开关放在 `demos/smart_home/Kconfig`，板级默认值放在
`board/esp32s3-box-3/configs/smart_home/defconfig`。这样一眼就能看出：哪些能力是
demo 默认启用的，哪些只是可选功能。
