# smart_home 多设备协作方案

## 1. 目标与结论

本方案把 `smart_home` 从“单个进程内维护虚拟设备表”的 demo，演进为能够协调多个真实设备、多个房间和多个协议的家庭控制系统。

推荐采用 **中心协调、边缘确定性执行** 的模型：

1. `cAGENT` 运行在家庭中控或网关，负责理解用户意图、生成执行计划、调用工具、处理会话和输出结果。
2. 设备节点和厂商网关不运行 LLM；它们仅暴露明确、受限、可验证的设备能力。
3. `device_service` 成为应用层唯一的设备状态和命令入口；Matter、MQTT、厂商 API 等均是可替换 adapter。
4. 所有设备动作必须经过应用 policy，而不能只依赖 LLM prompt 或 Markdown Skill。

```text
                         +--------------------------+
                         | Console / LVGL / Voice    |
                         +-------------+------------+
                                       |
                                       v
                         +--------------------------+
                         | cAGENT coordinator        |
                         | intent / plan / session   |
                         +-------------+------------+
                                       |
                         +-------------v------------+
                         | smart_home application    |
                         | policy + device_service   |
                         +-------------+------------+
                                       |
                  +--------------------+--------------------+
                  |                    |                    |
                  v                    v                    v
          Matter adapter          MQTT adapter        vendor adapter
                  |                    |                    |
              Matter fabric      edge devices     cloud / bridge device
```

本方案不把 MCP 当作设备总线。MCP 可用于 Agent 与外部能力的语义集成；设备发现、状态同步、低延迟控制和离线重试仍应由 Matter、MQTT 或本地 RPC 完成。

## 2. 当前基础与缺口

当前 `demos/smart_home` 已有适合演进的边界：

| 现有模块 | 当前职责 | 协作演进方向 |
|----------|----------|--------------|
| `agent/` | 装配 cAGENT、模型、工具、Skill | 增加计划/执行事件与设备请求 trace 透传 |
| `tools/` | LLM 可调用的智能家居动作 | 改为调用 `device_service`，不直接改状态 |
| `device/` | 内存中的虚拟设备表与场景 | 拆分为设备目录、状态影子、命令调度、adapter |
| `skills/` | 领域知识和安全建议 | 仅保留提示与解释，不能替代强制安全校验 |
| `ui/` | Console/LVGL 展示与本地控制 | 从 service 订阅状态快照，避免直接改设备对象 |
| `net/` | 设备联网 | 承担中控到网关的连接健康检查 |

当前 `smart_home_state_t` 同时被 LVGL 主线程和 Agent worker 使用。cAGENT 自身的 mutex 仅保护 Agent 的 ReAct loop，不能保护业务状态。因此真实设备接入前，必须先收敛为 `device_service` 的单一读写边界。

## 3. 架构选择

### 3.1 方案 A：中心协调（推荐）

一个家庭中控运行 cAGENT；所有设备通过 adapter 接入。中控完成跨设备场景，例如“睡眠模式”或“离家模式”。

优点：实现量可控、审计集中、适合当前 cAGENT 同步 ReAct loop。缺点：中控离线时无法执行依赖中控的新请求。

### 3.2 方案 B：分层协调

家庭中控负责规划，每个房间或协议网关负责局部执行和离线自动化。房间网关可以是一个无 LLM 的规则执行器。

适合设备数量较多、网络分区或需要本地故障隔离的家庭。第一阶段不建议在每个 MCU 上复制完整 cAGENT 和模型调用能力。

### 3.3 方案 C：对等协作

设备通过事件总线互相订阅并触发联动。例如门磁节点直接发布事件，灯光节点按规则响应。

该方案可降低路径延迟，但设备发现、权限、冲突、循环触发和升级兼容性明显更复杂。可作为稳定的 `device_service` 和事件模型之后的扩展，而不是第一阶段主架构。

## 4. 设备能力模型

应用层不应让 Agent 直接面对 Matter cluster、MQTT topic 或厂商字段。统一设备能力模型如下：

```text
device
  id:              全局稳定 ID，例如 matter:1/endpoint:3
  room:            living_room / bedroom / ...
  type:            light / thermostat / sensor / lock / ...
  adapter:         matter / mqtt / vendor_x / virtual
  capabilities:    on_off、level、temperature、sensor_read ...
  availability:    online / offline / degraded
  desired_state:   应用期望状态
  reported_state:  设备已上报状态
  version:         单调递增状态版本
```

命令统一为：

```json
{
  "request_id": "uuid-or-monotonic-id",
  "trace_id": "agent-request-id",
  "device_id": "matter:1/endpoint:3",
  "capability": "level",
  "command": "set",
  "arguments": {"on": true, "brightness": 40},
  "idempotency_key": "stable-retry-key",
  "ttl_ms": 10000,
  "expected_version": 42
}
```

返回值必须明确区分：

| 状态 | 含义 | cAGENT 的处理 |
|------|------|---------------|
| `accepted` | 命令已被 adapter 接收，未必完成 | 等待确认或向用户说明处理中 |
| `confirmed` | reported state 已符合 desired state | 可继续下一步 |
| `rejected` | policy、参数或权限拒绝 | 将结构化错误回传模型 |
| `timeout` | 未在 TTL 内确认 | 不盲目重试，先查询状态 |
| `conflict` | 状态版本已变化 | 重新读取状态并重新规划 |
| `offline` | 设备不可达 | 报告部分失败或按用户策略排队 |

## 5. 状态、并发与一致性

### 5.1 单一服务入口

新增应用层 `device_service`，至少提供：

```c
int smart_home_device_service_query(...);
int smart_home_device_service_command(...);
int smart_home_device_service_subscribe(...);
int smart_home_device_service_apply_report(...);
```

`tools/`、LVGL Panel 和 adapter 均不得直接读写 `smart_home_state_t`。服务内部使用 mutex 或单 worker queue，并向调用者返回不可变快照。这样可以避免 UI 本地操作与 Agent 工具调用竞争。

### 5.2 Desired / Reported 状态影子

命令提交时仅更新 `desired_state`；adapter 收到设备确认、订阅事件或轮询结果时更新 `reported_state`。只有二者匹配时才能把动作标记为完成。

对于只支持“尽力发送”的旧设备，应把确认状态标记为 `unknown`，不得向用户声称已经执行成功。

### 5.3 幂等、顺序与超时

1. 同一 `idempotency_key` 的重复命令返回第一次结果，不重复执行。
2. 对同一设备按 `device_id` 串行；不同设备可并行，但当前 cAGENT ReAct loop 仍顺序执行工具。
3. timeout 后先 `query`，确认没有成功后才重试。
4. 高风险设备（门锁、燃气、插座）需要更短 TTL、更严格确认和用户确认。

## 6. 跨设备场景执行

跨设备操作不能假设有分布式事务。场景使用 Saga，而不是 two-phase commit：

```text
用户：我要睡觉
  1. 读取相关设备快照和可用性
  2. 生成步骤：客厅灯关 → 卧室灯 10% → 空调 26℃
  3. 每一步提交命令并等待确认
  4. 失败时记录已完成步骤
  5. 根据场景定义决定：停止、继续无关步骤，或执行补偿
  6. 形成完整的成功/部分成功/失败结果
```

补偿必须谨慎：例如“空调设置失败”不应自动重新打开已关闭的灯。每个场景应声明其失败语义：`stop`、`continue` 或 `compensate`。

建议场景定义由静态 JSON/YAML 或 C 表描述，LLM 只能选择受支持的场景和参数，不能自行生成任意设备动作序列。

## 7. 安全与权限

安全链必须在 LLM 之外闭合：

```text
LLM tool call
  -> cAGENT tool enable/disable guard
  -> smart_home policy
  -> device_service capability validation
  -> adapter credential / transport authentication
  -> device confirmation
```

`agent_set_policy_callback()` 适合实现第一层业务策略。策略至少检查：家庭/用户身份、设备归属、工具是否启用、能力是否允许、参数范围、时间窗、风险等级和是否需要确认。

Skill 可用于告诉模型“夜间不要把亮度调高”，但真实亮度范围、门锁权限和危险操作确认必须由 policy 或 adapter 强制执行。

## 8. 协议 adapter 选择

| Adapter | 适用性 | 第一阶段建议 |
|---------|--------|--------------|
| Virtual | 保留现有演示和单元测试 | 必须保留 |
| MQTT | 自研节点、事件与状态影子 | 优先实现 |
| Matter | 跨品牌本地设备和标准能力 | 网关侧实现，逐品类验证 |
| 厂商云 API | 云端存量设备 | 独立模块，依赖正式授权 |
| 厂商网关本地 API | 某些存量设备 | 仅在稳定、合法、可维护时采用 |

对小米生态，优先通过设备或网关支持的 Matter 能力接入。非 Matter 的米家设备不应依赖逆向账号 token 或未授权云端接口；是否接入需单独确认小米的产品、区域、固件和正式合作权限。

## 9. 分期实施

### P1：应用内设备服务

1. 引入 `device_service` 和设备快照；虚拟设备仍作为第一个 adapter。
2. 改造 tools 和 LVGL，使其仅调用 service。
3. 将 `trace_id`、`request_id`、动作结果显示到 Console/LVGL。
4. 为设备级并发、超时和幂等键补充测试。

### P2：MQTT 设备协作

1. 设备目录与能力注册。
2. retained state / 事件 topic / command topic。
3. desired/reported 状态影子与在线状态。
4. 一个跨设备睡眠场景的 Saga 验证。

### P3：Matter 与家庭网关

1. 在资源更充足的家庭网关接入 Matter Controller 或 Bridge。
2. 将 Matter cluster 映射为统一 capability。
3. 覆盖灯光、温控、传感器等已验证品类。
4. 逐设备记录功能降级和确认语义。

### P4：持久化与多用户

1. 保存设备目录、场景、权限和最近状态。
2. 增加家庭、成员与设备组的授权模型。
3. 增加审计查询、恢复和离线队列策略。

## 10. 验收用例

| 用例 | 预期 |
|------|------|
| UI 与 Agent 同时控制同一盏灯 | 无数据竞争；最终状态可解释且有版本号 |
| 命令重试 | 相同幂等键不重复执行 |
| 设备执行但确认包丢失 | 先查询 reported state，不重复执行 |
| 睡眠场景中一台设备离线 | 返回部分成功，并列出完成/失败步骤 |
| 禁用 `set_ac` | LLM schema 不含该工具；即使收到旧调用也被拒绝 |
| 越权控制其他家庭设备 | policy 拒绝且记录审计事件 |
| Matter adapter 缺少能力 | 以 `not_supported` 返回，不伪造成功 |

## 11. 非目标

第一阶段不实现跨家庭联邦、设备间任意 P2P Agent 对话、分布式事务、无边界的动态脚本执行，也不把所有厂商私有协议放进 cAGENT 核心。cAGENT 保持通用 Agent core，设备业务和协议适配始终位于应用层或网关层。
