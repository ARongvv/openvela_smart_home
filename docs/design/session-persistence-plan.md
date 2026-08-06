# cAGENT 会话持久化方案

> 状态：2026-08-06，设计待实施。
> 本文档定义 cAGENT **session 持久化**的目标、方案选型、接口设计与实施计划。
> 与 `demos/smart_home/config/` 的持久化草案（settings/backends/policy/state/timers/secrets）
> 同属"补齐 README 已知限制（暂无持久化）"的范畴，本方案聚焦**会话（对话历史）**。
> 依赖关系：本方案的应用接入（P2）必须等待 config store 基础能力（config-store P1）与
> 本文的 cAGENT 内核 API（本文 P1）均完成；当前尚未提供 `sessions.example.json`。

---

## 一、目标与结论

### 1.1 目标

设备重启后，恢复上次会话的对话上下文，用户可继续对话而无需重新说明背景。
（现状：cAGENT session 纯内存，重启即失。）

### 1.2 结论

- **方案 2（内核加 export/import）**：cAGENT 内核新增 `agent_session_export()` /
  `agent_session_import()` 两个公共 API，完成"内存 ↔ JSON"序列化；文件读写由
  smart_home 应用层承担（挂进 `smart_home_config_store` 统一管理）。
- **接口只到字节，不碰文件系统**：内核不做 open/write/read，保持"核心是库、
  不绑平台/文件系统"的定位。
- **与 `agent_memory_snapshot`（长期记忆）划清边界**：export/import 是
  session 级"对话历史"序列化，snapshot 是 agent 级"长期记忆"扩展点（未来），
  二者不混用。

---

## 二、动机与现状

### 2.1 现状（代码事实）

- cAGENT session 存储在 `agent->sessions[]`（[agent_internal.h:80](packages/cAGENT/src/core/agent_internal.h#L80)），
  纯内存，`agent_destroy` 后丢失。
- 公共 API 只有清除/计数（[session.h](packages/cAGENT/include/cagent/session.h)）：
  `agent_session_clear / _clear_all / _count`，**无"读取/导出"能力**。
- `agent_memory_snapshot/restore`（[memory.h](packages/cAGENT/include/cagent/memory.h)）
  是长期记忆扩展点，当前返回 `AGENT_ERROR_NOTSUP`（占位）。
- README 已承认"暂无持久化"，设备重启后模型配置、会话、设备状态全部丢失。

### 2.2 为什么现在做

任务 B/C（多设备协作 / MCP）接入后，会话持久化的价值上升：
- 用户与中控的多轮对话（含跨设备指令）不应因重启丢失；
- 持久化同时服务于审计/复盘（导出为只读记录）。

---

## 三、关键前提：session 数据结构"天生可序列化"

[memory_internal.h:79-93](packages/cAGENT/src/memory/memory_internal.h#L79-L93) 的
内部消息条目是**纯结构体、内拷贝、有界、无指针**：

```c
typedef struct {
    agent_message_role_t role;            /* 枚举，可数值化 */
    char content[CAGENT_SESSION_CONTENT_MAX_SIZE]; /* 内拷贝 */
    size_t content_len;
    char tool_call_id[64];               /* 仅 TOOL 消息 */
    agent_session_tool_call_t tool_calls[CAGENT_SESSION_MAX_TOOL_CALLS]; /* 内拷贝 */
    uint32_t tool_call_count;
    uint64_t timestamp_ms;
    bool turn_boundary;
} agent_session_entry_t;
```

**影响**：无需深拷贝/生命周期处理，可直接逐字段序列化为 JSON；反序列化
逐条重建即可。session 大小有界（`CAGENT_MAX_SESSION_MESSAGES=24` × 固定条目），
落盘大小可预测（约 ≤24KB/会话）。

---

## 四、方案选型

| 方案 | 内核改动 | 恢复质量 | 实现量 | 结论 |
|------|---------|---------|--------|------|
| **1. 应用层序列化** | 0，但无"读 session"公共 API，做不成 | 完整 | 中（要补读能力） | 不选 |
| **2. 内核加 export/import** | +2 公共 API（~200 行） | **完整（含 tool_calls）** | 中 | **采用** |
| **3. 应用层记流水** | 0 | 仅对话（无 tool 历史） | 最小 | 二期备选 |

**选 2 的理由**：
1. session 结构"天生可序列化"，export/import 是"把已有数据序列化"的**缺口补充**，
   不是新能力——符合 cAGENT"修缺口不扩边界"原则；
2. 完整恢复（含 tool_calls）对"重启后继续多设备协作对话"有价值；
3. 方案 2 的 API 同时服务审计/导出（只读复用 export）。

---

## 五、接口设计

### 5.1 公共 API（[session.h](packages/cAGENT/include/cagent/session.h) 新增）

```c
/**
 * 导出指定 session 全部消息为 JSON 字符串。
 *
 * 输出格式见第六节 JSON Schema。buf 由调用者分配，容量不足返回 AGENT_ERROR_LIMIT。
 * session_id 为 NULL 时使用默认 session。
 */
int agent_session_export(agent_t *agent,
                         const char *session_id,
                         char *buf, size_t buf_size);

/**
 * 从 JSON 字符串恢复 session（逐条重建）。
 *
 * 与 export 对称：先清空目标 session，再按消息顺序重建，
 * 保持 tool calling 消息链完整（user → assistant(tool_calls) → tool → assistant）。
 * json 非法、字段越界或超上限时返回 AGENT_ERROR_PARSE / AGENT_ERROR_LIMIT，
 * 不产生部分恢复的脏状态。
 */
int agent_session_import(agent_t *agent,
                         const char *session_id,
                         const char *json);
```

**放置位置**：session.h。cAGENT 公共头文件按**操作对象/能力域**分（tools.h=工具、
skill.h=Skill、session.h=Session、memory.h=长期记忆/快照），而非按 src/ 实现目录分。
export/import 操作对象是 Session（对话历史），与 `agent_session_clear/count` 同域，
放 session.h 天经地义；同时与 memory.h 的 `agent_memory_snapshot/restore`（agent 级
长期记忆）**天然隔离**，避免"会话导出"与"长期记忆"混淆。
（实现仍放 session_mgr.c：export/import 需调用其内部 `agent_session_add_*` 静态函数，
同文件直接调，且与现有 `agent_session_clear` 的"声明在 session.h、实现在
session_mgr.c"模式一致。）

**所有权**：buf / json 由调用者持有；内核只读不拷贝，返回后即失效。

### 5.2 接口边界（守住定位的四条）

1. **只到字节**：export 输出 JSON 字符串，import 接收 JSON 字符串；**不 open/
   write/read 文件**——文件层是应用层职责（库不绑文件系统）。
2. **有界**：尊重 `CAGENT_MAX_SESSION_MESSAGES` / `CAGENT_SESSION_MAX_TOOL_CALLS`
   上限；超限拒绝，不无界分配。
3. **可裁剪**：Kconfig `CAGENT_ENABLE_SESSION_PERSIST`（默认 n），不启用时不编译
   这段代码，零成本。
4. **零第三方依赖**：export/import 用手写 JSON writer/parser（复用 session_mgr.c
   已有的 `append_json_string` 等 helper），不引入 cJSON，保持 core 零依赖。

### 5.3 实现要点（session_mgr.c 内）

- **export**：遍历 `session->entries[0..count]`，每个 entry 按 role/content/
  tool_call_id/tool_calls/timestamp/turn_boundary 写入 JSON 数组。
- **import**：解析 JSON 数组，对每条调用**内部** `agent_session_add_user /
  add_assistant / add_assistant_tool_calls / add_tool`（同 .c 内直接调，不走公共
  `agent_session_append`）逐条重建——复用现有"保持 tool 链完整"逻辑。
- **原子性**：import 先校验全部消息合法，再清空重建；任一条非法即整体失败，
  不产生"半恢复"的 session。
- **与 snapshot 不混**：export/import 是独立 session 级 API，不复用
  `agent_memory_snapshot` 的语义（后者是 agent 级长期记忆，未来实现）。

---

## 六、JSON Schema（export 输出 / import 输入）

```json
{
  "version": 1,
  "session_id": "default",
  "messages": [
    {
      "role": "user",
      "content": "打开客厅灯",
      "timestamp_ms": 1785945600000
    },
    {
      "role": "assistant",
      "content": "",
      "tool_calls": [
        {"id": "call_1", "name": "set_light", "arguments": {"room": "living_room"}}
      ],
      "timestamp_ms": 1785945601000
    },
    {
      "role": "tool",
      "tool_call_id": "call_1",
      "content": "{\"ok\":true}",
      "timestamp_ms": 1785945601200
    },
    {
      "role": "assistant",
      "content": "已为您打开客厅灯。",
      "timestamp_ms": 1785945602000
    }
  ]
}
```

**规则**：
- 必须含整数 `version`；当前只接受 `1`，未知版本拒绝（与 config/README 通用规则一致）。
- `role` 仅接受 `system / user / assistant / tool`（`agent_message_role_t`）。
- `tool_calls` 仅出现在 assistant 消息；`tool_call_id` 仅出现在 tool 消息。
- 消息数 ≤ `CAGENT_MAX_SESSION_MESSAGES`，单条 content ≤
  `CAGENT_SESSION_CONTENT_MAX_SIZE`，tool_calls ≤ `CAGENT_SESSION_MAX_TOOL_CALLS`，
  arguments ≤ `CAGENT_SESSION_TOOL_CALL_MAX_SIZE`——超限拒绝。
- 未知字段记录告警并忽略（非安全字段）。

---

## 七、应用层接入（smart_home 侧）

### 7.1 文件读写（方案 2 的另一半）

| 文件 | 改动 |
|------|------|
| `demos/smart_home/config/sessions.example.json` | **本文 P2 时新增**模板（空 messages 数组）；当前不存在 |
| `demos/smart_home/src/config/smart_home_config_store.c` | 本文 P2 时挂进统一 config store，作为第 6 个文件，复用原子写与损坏处置 |
| `demos/smart_home/src/agent/smart_home_agent.c` | 启动时 `import(读文件)`；每次 `agent_run` 结束后 `export(写文件)` |

**保存时机**（讨论后建议）：
- 每次 `agent_run` 结束后 export（保证崩溃最多丢一轮）；
- 或退出时 export（简单，但崩溃丢全部）。**建议前者**。

**恢复时机**：
- 启动时自动 import `sessions.json` 到 default 会话；
- `agent_session_clear_all()` 同时清空 `sessions.json`（一致性）。

### 7.2 与 config store 的关系

`sessions.json` 与 backends/settings/policy/state/timers 共用一套
`smart_home_config_store` 机制（cJSON 加载/校验/原子写/损坏回退），
不另起炉灶。该文件在损坏时保留原文件、跳过恢复并创建新会话；**secrets 相关字段
（api_key/token）绝不进 sessions.json**。

### 7.3 安全

- sessions.json 含用户对话内容，按 `state.json` 同级对待（非敏感但需权限保护）；
- 导出内容经 JSON 转义，不得注入控制字符；
- 日志不得打印 session 全文。

---

## 八、对 cAGENT 定位的影响评估

| 条件 | 满足 | 说明 |
|------|------|------|
| 不碰文件系统 | ✅ | 接口只到 JSON 字节，文件是应用层职责 |
| 有界可裁剪 | ✅ | 上限 + Kconfig 默认 n |
| 不与 snapshot 混淆 | ✅ | 独立 session 级 API，不复用 snapshot 语义 |
| 不引入第三方依赖 | ✅ | 手写 JSON writer/parser，core 零依赖 |
| 不改变 ReAct 语义 | ✅ | 纯新增序列化，不动 loop / tool / policy |

**结论**：方案 2 是"把已有 session 数据序列化"这一缺口的合理补充，不破坏
cAGENT"核心是库、不绑平台"的定位。

---

## 九、测试用例

| 用例 | 预期 |
|------|------|
| export 空 session | 输出 `{"version":1,"session_id":"default","messages":[]}` |
| export → import 往返 | 消息数、角色、content、tool_calls、顺序完全一致 |
| import 非法 JSON | 返回 AGENT_ERROR_PARSE，session 不变（无脏状态） |
| import 超上限消息数 | 返回 AGENT_ERROR_LIMIT，拒绝 |
| import 未知 version | 拒绝 |
| import 后 agent_run | 模型能看到恢复的历史（multi-turn 上下文） |
| 应用层写文件崩溃 | 原子 rename，sessions.json 保持上次完整版本 |
| Kconfig 关闭 | 无 export/import 符号，编译通过，无体积增加 |

测试放在 `packages/cAGENT/tests/`（若建）或 addons 的 host 测试风格
（链接真实 cAGENT 静态库 + mock model）。

---

## 十、分期实施

| 阶段 | 内容 | 依赖 |
|------|------|------|
| **P1** 内核 API | `agent_session_export/import` + Kconfig + host 单元测试（往返/非法/上限） | 无 |
| **P2** 应用接入 | `sessions.example.json` + config store 挂载 + smart_home 启动恢复/运行后保存 | 本文 P1 + config-store P1 |
| **P3**（可选）UI | Settings 页"清除会话"入口、会话状态显示 | P2 |
| **P4**（可选）多会话 | 按 session_id 多文件管理（`sessions_<id>.json`） | P2，视比赛范围 |

---

## 十一、非目标

1. 不做 agent 级长期记忆（`agent_memory_snapshot` 仍为未来扩展点，本方案不实现）。
2. 不加密 session 文件（演示环境明文；真机建议 chip 安全存储，属 secrets 范畴）。
3. 不自动摘要/压缩历史（session 有界，`CAGENT_MAX_SESSION_MESSAGES` 淘汰逻辑已够）。
4. 不跨设备同步会话（多设备协作的会话仍在各自本地）。
