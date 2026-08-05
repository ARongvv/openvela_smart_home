# smart_home 工具启用/禁用接入实现方案

> 演进说明：本文前半部分记录已落地的 9 工具静态管理方案。Node/MCP 动态工具接入后的目标
> 方案以 `docs/design/cagent-tool-introspection-group-id-design.md` 为准：`group_id` 管应用定义的
> 生命周期/来源，`category_id` 管应用定义的展示分类，`flags` 管 core 通用风险属性。

## 目标

在 smart_home 应用层接入 cAGENT 的工具启用/禁用能力，并在 LVGL 设置页提供逐个工具开关，用于展示和验证 Agent 工具权限控制能力。

该方案服务于复赛安全增强方向：用户可以在设备端动态关闭某些 Agent 工具，使其不再暴露给 LLM，也无法被执行；同时保留查询类工具和 Skill 读取能力，形成可演示、可测试的最小安全治理闭环。

## 设计原则

1. cAGENT 保持通用框架定位，只提供工具状态查询和启用/禁用能力。
2. smart_home 负责来源/展示数字的应用语义、显示名称、安全默认值和 LVGL 交互。
3. 已落地阶段由静态工具表生成开关；动态工具阶段改为 cAGENT 自省 snapshot 驱动。
4. 工具状态切换默认对下一轮 Agent 调用生效；Agent 正在运行时不建议切换。
5. 不引入任意工具名输入框，不把工具权限管理做成复杂用户/角色系统。

## 当前基础

cAGENT 已经实现了工具启用/禁用的基础闭环：

| 能力 | 当前状态 | 说明 |
|------|----------|------|
| 禁用标志 | 已实现 | `AGENT_TOOL_FLAG_DISABLED` |
| 设置接口 | 已实现 | `agent_tool_set_enabled(agent, name, enabled)` |
| schema 过滤 | 已实现 | 禁用工具不会进入 LLM tools schema |
| 执行拦截 | 已实现 | 禁用工具被调用时返回结构化错误 |
| 状态查询 | 已实现 | `agent_tool_is_enabled()` 查询单个工具启用状态 |

smart_home 已注册 9 个 LLM 可见工具，并在应用层提供工具访问表和按工具名启用/禁用接口，LVGL Settings 页通过逐个开关接入该能力。

## cAGENT 侧最小补充

cAGENT 公共 API 已增加只读查询接口：

```c
int agent_tool_is_enabled(const agent_t *agent,
                          const char *name,
                          int *enabled);
```

语义：

| 返回值 | 含义 |
|--------|------|
| `AGENT_OK` | 查询成功，`*enabled` 为 `0` 或 `1` |
| `AGENT_ERROR_INVALID` | 参数非法 |
| `AGENT_ERROR_NOTFOUND` | 工具不存在 |

不建议把该接口设计为直接返回布尔值，因为需要区分“工具不存在”和“工具存在但被禁用”。

可选但不作为第一阶段要求：

```c
int agent_tool_get_flags(const agent_t *agent,
                         const char *name,
                         uint32_t *flags);
```

第一阶段 smart_home 可以通过应用侧静态工具表维护分类信息，cAGENT 只负责真实 enabled 状态。
第一阶段已给 `agent_tool_t` 增加通用 `category_id`；动态工具阶段再通过只读 info/list API
返回 group/category/flags/enabled。core 只存储，不解释应用分类，也不据此授权。

## smart_home 应用层接口

在 `demos/smart_home/src/agent/smart_home_agent.h` 中增加应用层 API：

```c
int smart_home_agent_app_set_tool_enabled(smart_home_agent_app_t *app,
                                          const char *tool_name,
                                          int enabled);

int smart_home_agent_app_is_tool_enabled(const smart_home_agent_app_t *app,
                                         const char *tool_name,
                                         int *enabled);
```

实现放在 `demos/smart_home/src/agent/smart_home_agent.c`，LVGL Settings 页通过这些接口初始化和切换工具开关。

`set` 接口职责：

1. 校验 `app`、`app->agent`、`tool_name`。
2. 调用 `agent_tool_set_enabled()`。
3. 更新 `app->system_status.tools_status`。
4. 失败时写入 `app->system_status.last_error`。

`is` 接口职责：

1. 调用 `agent_tool_is_enabled()`。
2. 返回 cAGENT 内部真实状态。
3. 供 LVGL 设置页初始化和失败回滚使用。

## 工具分组表

smart_home 应维护一份静态工具描述表，作为 LVGL 设置页的唯一数据源：

| 工具名 | 显示名 | 分组 | 默认状态 | 建议 |
|--------|--------|------|----------|------|
| `get_home_status` | Home Status | Query | 启用 | 建议允许关闭，但默认开启 |
| `get_weather` | Weather | Query | 启用 | 可关闭 |
| `list_timers` | Timers | Query | 启用 | 可关闭 |
| `set_light` | Light Control | Control | 启用 | 安全模式下可关闭 |
| `set_ac` | AC Control | Control | 启用 | 安全模式下可关闭 |
| `run_scene` | Scene Control | Control | 启用 | 安全模式下可关闭 |
| `set_timer` | Create Timer | Control | 启用 | 安全模式下可关闭 |
| `cancel_timer` | Cancel Timer | Control | 启用 | 安全模式下可关闭 |
| `read_skill` | Read Skill | Skill | 启用 | 默认开启，关闭后 Agent 指令扩展能力会下降 |

当前实现使用以下本地类型：

```c
typedef enum {
    SMART_HOME_TOOL_GROUP_QUERY = 0,
    SMART_HOME_TOOL_GROUP_CONTROL,
    SMART_HOME_TOOL_GROUP_SKILL
} smart_home_tool_group_t;

typedef struct {
    const char *name;
    const char *label;
    smart_home_tool_group_t group;
    int default_enabled;
} smart_home_tool_access_item_t;
```

该表建议放在 `smart_home_agent.c` 或独立 `smart_home_tool_access.c`。如果后续还要复用到文档/测试，独立文件更清晰。

动态工具阶段将其迁移为展示分类，并为 0 保留“未分类”语义：

```c
typedef enum {
    SMART_HOME_TOOL_CATEGORY_UNSPECIFIED = 0,
    SMART_HOME_TOOL_CATEGORY_QUERY = 1,
    SMART_HOME_TOOL_CATEGORY_CONTROL = 2,
    SMART_HOME_TOOL_CATEGORY_SKILL = 3,
} smart_home_tool_category_t;
```

本地 9 个工具注册时显式填写 category；Node/MCP 工具只接受 gateway/bridge 经本地映射后的
category，未知分类写 0。category 只决定 UI 栏目，安全策略始终读取 flags 和精确工具规则。

## LVGL 设置页交互

在 Settings 页增加折叠卡片：

```text
Tool Access        -
Query
  Home Status       [on]
  Weather           [on]
  Timers            [on]

Control
  Light Control     [on]
  AC Control        [on]
  Scene Control     [on]
  Create Timer      [on]
  Cancel Timer      [on]

Skill
  Read Skill        [on]
```

交互建议：

1. 使用 `lv_switch` 表示开关状态。
2. 页面创建时通过 `smart_home_agent_app_is_tool_enabled()` 初始化 switch。
3. 用户切换 switch 后调用 `smart_home_agent_app_set_tool_enabled()`。
4. 成功后更新 Settings 状态提示，例如 `set_ac disabled.`。
5. 失败时将 switch 回滚到真实状态，并显示错误。
6. Agent 请求进行中时，禁用 switch 或提示 `Agent is running; try again after current request.`。

不建议第一阶段实现：

1. 工具名输入框。
2. 工具搜索。
3. 用户角色/权限模型。
4. 权限持久化。
5. 一键关闭所有工具。

## UI 状态结构调整

在 `smart_home_lvgl_t` 中增加 Tool Access 相关控件指针：

```c
#define SMART_HOME_TOOL_ACCESS_MAX 9

lv_obj_t *settings_tool_access_body;
lv_obj_t *settings_tool_access_toggle;
lv_obj_t *settings_tool_switches[SMART_HOME_TOOL_ACCESS_MAX];
```

如果希望减少 `smart_home_lvgl_t` 字段，也可以不保存每个 switch 指针，只在事件回调中通过 `lv_event_get_user_data()` 传递工具描述项。但为了失败回滚和刷新状态，保留数组更直接。

## 并发与生效时机

建议第一阶段采用简单规则：

1. Agent 请求进行中不允许切换工具开关。
2. 如果 UI 未能准确判断请求状态，则允许切换，但文档说明“对下一轮请求生效”。
3. cAGENT 已经在执行时检查 disabled 状态，因此即使模型持有旧 schema，也无法执行已禁用工具。

这样可以避免在一次 ReAct loop 中途修改 tools schema 引起语义混乱。

## 测试用例

| 用例 | 操作 | 预期 |
|------|------|------|
| 默认状态 | 打开 Settings 页 | 9 个工具开关默认开启 |
| 禁用查询工具 | 关闭 `get_weather` | 下一轮 tools schema 不包含 `get_weather` |
| 禁用控制工具 | 关闭 `set_ac` 后请求“打开空调” | Agent 不应成功调用 `set_ac` |
| 直接执行拦截 | 禁用 `set_light` 后构造该 tool call | 返回 `tool is disabled` 或结构化错误 |
| 重新启用 | 重新打开 `set_light` | 下一轮可再次调用灯光控制 |
| 运行中切换 | Agent 请求进行中点击开关 | UI 拒绝切换或提示稍后再试 |
| Skill 读取关闭 | 关闭 `read_skill` | Agent 不再能读取完整 Skill 内容 |
| 不存在工具 | 查询或设置未知工具名 | 返回 `AGENT_ERROR_NOTFOUND` |

## 推荐实现顺序

1. 在 cAGENT 增加 `agent_tool_is_enabled()`。
2. 在 smart_home 增加应用层 set/is tool enabled API。
3. 增加 smart_home 静态工具表。
4. 在 LVGL Settings 页新增 Tool Access 折叠卡片。
5. 接入 switch 事件、状态提示和失败回滚。
6. 补充最小测试或手工验证日志。
7. 在 README 或复赛增量文档中说明“工具级启用/禁用”属于安全增强能力。

## 方案结论

逐个工具开关适合作为 smart_home 的安全增强展示点。它能把 cAGENT 的工具注册、schema 生成、执行 guard 和应用侧安全策略连成一个可视化闭环。

第一阶段应保持实现克制：cAGENT 只补查询 API，smart_home 维护静态工具表，LVGL 设置页提供分组开关。这样既有比赛展示价值，也不会把嵌入式端 UI 和 Agent 核心做重。
