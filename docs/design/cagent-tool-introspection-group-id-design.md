# cAGENT 工具分组、展示分类与只读自省 API 设计

> 状态：第一阶段已实现 `agent_tool_t.category_id` 及 smart\_home 本地工具注册；
> `agent_tool_info_t`、list/get 自省 API、policy `tool_info` 和远端 category 映射待实现。
> 适用范围：`packages/cAGENT`、`packages/cagent_addons`、`demos/smart_home`。
> 目标版本：全量注册本地、Node、MCP 工具的当前方案。

## 一、背景与问题

cAGENT 已提供工具注册、注销、启用和禁用能力，内部 registry 也保存工具数量、名称、
description、schema、flags、`group_id` 和 timeout。但公共 API 当前只能按名称查询 enabled，
应用不能通过 cAGENT 公共接口枚举已注册工具或查看工具定义。

在只有 9 个静态本地工具时，smart\_home 可以维护静态工具访问表。引入 Node/MCP 动态工具、
工具策略持久化、LVGL 动态管理页和手机 App 后，应用需要知道 cAGENT 中**实际生效的工具
集合**，继续拼接本地静态表和每个 provider 私有目录会产生以下问题：

- UI、持久化配置和 registry 可能出现工具集合或 enabled 状态不一致；
- 每增加一种动态来源都要增加一套特殊枚举逻辑；
- policy 若根据 `node_`、`mcp_` 前缀判断来源，容易把命名习惯误当安全边界；
- 未来 MCP exporter 和诊断接口缺少稳定的只读元数据入口。

因此，本设计冻结三个相互正交的工具属性，以及一组只读自省契约：

1. `agent_tool_t.group_id` 是应用定义的**生命周期/来源分组**；
2. 新增 `agent_tool_t.category_id`，表示应用定义的**展示分类**；
3. `agent_tool_t.flags` 继续表示 cAGENT core 通用的**可见性与风险属性**；
4. cAGENT 增加受控的只读工具自省 API，供应用管理面读取 registry 的真实状态。

## 二、设计原则

1. **cAGENT 保持通用**：core 只存储和返回 `group_id`、`category_id`，不解释 Node/MCP、
   Query/Control/Skill 等应用数字语义。
2. **来源由可信注册方确定**：远端节点或 MCP server 不得自行声明 group；gateway/glue 在
   注册时根据可信接入路径赋值。
3. **来源、展示和风险正交**：`group_id` 管生命周期/来源，`category_id` 管 UI 展示分类，
   `flags` 管 core 通用可见性与风险；三个字段不能互相推导或替代。
4. **只读自省不等于执行入口**：本期不增加 `execute_by_name()`，外部调用仍必须经过正常
   policy、guard、参数上限和 timeout 链。
5. **不暴露 registry 内部地址**：公共 API 不返回 `agent_tool_entry_t *`，不暴露
   `execute` 函数指针和 `user_data`。
6. **遵守现有串行模型**：`agent_run()`、registry mutation、enabled 修改和自省由应用的
   agent worker 串行化；本设计不借机给 core 增加全局 registry mutex。

## 三、三个正交属性的语义

### 3.1 cAGENT core 通用契约

cAGENT 公共工具定义扩展为：

```c
uint16_t group_id;    /* 应用定义的生命周期/来源分组，0 = 默认组 */
uint16_t category_id; /* 应用定义的展示分类，0 = 未分类 */
```

core 不定义 `AGENT_TOOL_GROUP_NODE`、`AGENT_TOOL_GROUP_MCP` 或
`AGENT_TOOL_CATEGORY_CONTROL`，也不根据 group/category 自动执行 policy、批量启停或 schema
过滤。这样其他 cAGENT 应用仍可把 group 用作 provider、插件域、租户或业务模块，把
category 用作自己的页面分类、能力域或菜单结构。

### 3.2 smart\_home + cagent\_addons 来源编码

本项目冻结以下来源编码：

```c
typedef enum {
    CADDONS_TOOL_LOCAL = 0,
    CADDONS_TOOL_NODE  = 10,
    CADDONS_TOOL_MCP   = 20,
} caddons_tool_origin_t;
```

| group\_id | 来源    | 注册方                      | 说明                     |
| --------: | ----- | ------------------------ | ---------------------- |
|       `0` | LOCAL | smart\_home              | 本地业务工具；也是 cAGENT 默认组   |
|      `10` | NODE  | cagent\_addons Node glue | 来自 OpenClaw Node 的远程工具 |
|      `20` | MCP   | cagent\_addons MCP glue  | 来自主机 sidecar 的 MCP 工具  |

来源编码继续采用 addons 已冻结的 `0/10/20`，不因新增独立 `category_id` 改成另一套值。
group 和 category 位于不同字段，即使数值相同也没有程序语义冲突；日志必须带字段名输出，
避免只打印裸数字。保留 `0/10/20` 还能维持现有 catalog、测试和文档兼容。

`group_id` 在 smart\_home 中表示生命周期/能力来源，不表示 transport：Node 从 WS 改为 MQTT
后仍然是 NODE=10；MCP sidecar 从 plain HTTP 升级为 TLS 后仍然是 MCP=20。

### 3.3 category\_id 展示分类

`category_id` 只表达“在当前应用的管理面中放到哪里展示”，不承担来源识别、生命周期管理或
安全授权。`0` 在所有应用中统一表示“未分类”；其他数值全部由应用定义。smart\_home 第一版
沿用现有 UI 的三个栏目，但重命名以消除旧 `GROUP` 命名歧义：

```c
typedef enum {
    SMART_HOME_TOOL_CATEGORY_UNSPECIFIED = 0,
    SMART_HOME_TOOL_CATEGORY_QUERY = 1,
    SMART_HOME_TOOL_CATEGORY_CONTROL = 2,
    SMART_HOME_TOOL_CATEGORY_SKILL = 3,
} smart_home_tool_category_t;
```

这组数字属于 smart\_home，不进入 cAGENT 公共枚举，也不进入 cagent\_addons 的通用常量。
未来若 UI 改成 Status / Device / Automation / Knowledge，只修改应用映射和展示文本，不改变
`group_id`、tool name 或 policy key。

### 3.4 与风险属性的关系

同一个工具同时具有三类属性：

```text
origin/lifecycle = LOCAL / NODE / MCP            <- group_id
display category = QUERY / CONTROL / SKILL       <- category_id
risk/visibility  = READ_ONLY / SIDE_EFFECT / ... <- AGENT_TOOL_FLAG_*
```

例如：

```text
get_home_status                      group=LOCAL category=QUERY   flags=READ_ONLY
node_sensor_get_temperature          group=NODE  category=QUERY   flags=READ_ONLY
mcp_homeassistant_set_switch         group=MCP   category=CONTROL flags=SIDE_EFFECT
```

`category_id=CONTROL` 不能自动推导出 SIDE\_EFFECT；例如“生成控制建议”可以显示在 Control
栏目但仍是只读。反过来，某个未分类工具也可能有副作用。因此 policy 必须以 `flags` 和精确
工具规则为准，`category_id` 只用于显示、筛选和排序。

### 3.5 注册规则

本地 9 个工具通过 `agent_register_tool_simple()` 注册时，临时 `agent_tool_t` 被清零，
`group_id=0` 符合 LOCAL 约定，但 `category_id` 也会保持 0。为了让 cAGENT 自省结果成为 UI
分类的单一事实来源，本地 9 个工具应改用完整 `agent_register_tool()`，或增加一个仅由
smart\_home 内部使用的注册 helper，显式写入 category。handler、schema 和工具颗粒度不变。

Node/MCP 动态 glue 必须使用完整的 `agent_register_tool()`，并设置：

```c
tool.group_id = (uint16_t)entry->descriptor.origin;
tool.category_id = entry->descriptor.category_id;
```

远端输入只能提供 command、description、schema、risk 等受限 metadata，不能覆盖 `origin`。
远端 category 也只能作为建议值：Node gateway/MCP bridge 必须通过应用 allowlist 或映射表将其
转换为本地 `category_id`；未知或未配置时写 0，由 UI 放入 Other/Uncategorized。来源由可信
接入路径确定，风险由受信任映射生成，展示分类不得参与授权。

`agent_register_tool_simple()` 保持现有签名和兼容语义：未显式分类的工具得到
`group_id=0, category_id=0`。不为两个应用字段继续扩张 simple API 参数列表。

### 3.6 名称前缀的定位

继续保留 `node_<node_id>_<command>` 和 `mcp_<server>_<tool>`，因为它们有助于 LLM、日志、
审计和现场排障。但 prefix 不是唯一身份，也不是授权依据：

- registry 唯一身份是完整 public name；
- 远程实际路由身份是 addons catalog 中的 `route_id`；
- 来源 policy 使用 `group_id`；
- provider 在线状态和 connection generation 使用 addons catalog。

禁止根据工具名前缀反推出 URL、凭据或真实路由，也禁止让名字以 `node_` 开头的本地工具
自动获得 NODE 权限。

## 四、只读工具自省 API

### 4.1 公共信息结构

在 `cagent/tools.h` 中新增：

```c
typedef struct {
    const char *name;
    const char *description;
    const char *input_schema_json;

    uint16_t group_id;
    uint16_t category_id;
    uint32_t flags;
    uint32_t timeout_ms;

    int enabled;
} agent_tool_info_t;
```

字段语义：

| 字段                  | 语义                                   |
| ------------------- | ------------------------------------ |
| `name`              | registry 唯一工具名，也是持久化策略的稳定 key        |
| `description`       | 注册时提供的工具说明，可为 NULL                   |
| `input_schema_json` | 注册时提供的 JSON Schema，可为 NULL           |
| `group_id`          | 应用定义的生命周期/来源分组；smart\_home 中为 Local/Node/MCP |
| `category_id`       | 应用定义的展示分类；0 表示未分类                         |
| `flags`             | `AGENT_TOOL_FLAG_*` 原始组合，包含可见性和风险属性  |
| `timeout_ms`        | 工具自身配置值；0 表示使用 agent 默认 tool timeout |
| `enabled`           | 由 DISABLED flag 计算出的便捷状态，1=启用、0=禁用   |

不把 `call_count` 放入第一版 `agent_tool_info_t`。调用统计属于运行时 telemetry，未来如需
暴露应单独设计 stats API，避免工具定义查询与统计生命周期耦合。

### 4.2 枚举接口

```c
int agent_tool_list(const agent_t *agent,
                    agent_tool_info_t *items,
                    size_t capacity,
                    size_t *count);
```

契约：

1. `agent` 或 `count` 为 NULL，返回 `AGENT_ERROR_INVALID`；
2. `items == NULL && capacity == 0` 合法，只查询当前工具总数；
3. `items == NULL && capacity != 0` 返回 `AGENT_ERROR_INVALID`；
4. `*count` 始终返回 registry 中的工具总数；
5. `capacity >= *count` 时复制全部条目并返回 `AGENT_OK`；
6. `capacity < *count` 时复制前 `capacity` 项并返回 `AGENT_ERROR_LIMIT`；
7. 枚举包含 disabled 工具，否则管理面无法重新启用它；
8. 枚举包含非 LLM-visible 工具，由应用根据 flags、身份和页面权限过滤；
9. 顺序只代表当前 registry 顺序，注册/注销后可能变化，不得持久化数组下标。

当前 smart\_home 工具上限计划为 24，可以在 agent worker 或应用 view model 中使用有界数组：

```c
agent_tool_info_t tools[CAGENT_MAX_TOOLS];
size_t count = 0;
int ret = agent_tool_list(agent, tools, CAGENT_MAX_TOOLS, &count);
```

### 4.3 按名称查询详情

```c
int agent_tool_get_info(const agent_t *agent,
                        const char *name,
                        agent_tool_info_t *info);
```

返回值：

| 返回值                    | 含义                   |
| ---------------------- | -------------------- |
| `AGENT_OK`             | 查询成功，`info` 已填写      |
| `AGENT_ERROR_INVALID`  | agent、name 或 info 为空 |
| `AGENT_ERROR_NOTFOUND` | registry 中没有该工具      |

该接口保留现有 `agent_tool_is_enabled()`；后者仍适合只关心 enabled 的简单调用方，不因新增
详情 API 而删除或改变语义。

### 4.4 所有权与生命周期

`agent_tool_info_t` 本身由值复制返回，但其中三个字符串是**借用指针**。它们由原注册方
持有，其生命周期沿用 `agent_register_tool()` 的现有契约。

借用指针只允许在以下条件下使用：

- 工具仍处于已注册状态；
- 没有发生下一次 registry mutation；
- 原注册方没有违反注册生命周期提前释放 metadata。

注销会对固定 registry 数组执行移动，addons 也可能在注销完成后释放远程 descriptor。
因此 LVGL、手机协议、跨线程消息或异步 view model 必须在 agent worker 中复制所需字符串，
不能长期保存 `agent_tool_info_t` 中的指针。

公共 API 不返回：

- `agent_tool_entry_t *`；
- `agent_tool_t *`；
- `execute`；
- `user_data`；
- registry 数组地址。

### 4.5 并发契约

当前 cAGENT registry 没有内部锁，自省接口与现有注册、注销、set\_enabled 一样，不提供并发
mutation 安全保证。smart\_home 必须采用：

```text
LVGL / 手机服务 / transport 请求工具清单
                  ↓ 投递查询任务
              agent worker
                  ↓ registry 保持稳定
        agent_tool_list/get_info
                  ↓ 深拷贝应用 view model
          返回 UI 或通信线程
```

禁止在以下路径直接枚举：

- LVGL callback 与 agent worker 并发；
- transport reader callback；
- Node/MCP 正在投递 register/unregister mutation 时；
- 远程工具 callback 正在执行且应用准备销毁 catalog 时。

本期不为自省 API 单独增加 core mutex。未来如果 cAGENT 整体支持并发 registry mutation，
应统一设计 registry snapshot/generation，而不是只给 list API 局部加锁。

## 五、policy 接入

### 5.1 当前缺口

当前 `agent_policy_request_t` 只有 tool call 的名称和参数，policy callback 不能直接读取
`group_id`。让 policy 从 `user_data` 取 agent 后再次调用 `agent_tool_get_info()` 虽然可行，
但会重复查找，并会给未来 registry 加锁引入重入风险。

### 5.2 建议扩展

在 policy request 中增加只读工具信息：

```c
typedef struct {
    agent_policy_action_t action;
    const agent_tool_call_t *tool_call;
    const agent_tool_info_t *tool_info;
    const char *session_id;
    const char *trace_id;
} agent_policy_request_t;
```

执行链已经先完成 registry lookup，因此 `tool_guard.c` 应直接基于同一个 registry entry 构造
栈上 `agent_tool_info_t`，并在 policy callback 期间借用：

```text
registry lookup
  → enabled 检查
  → 构造 tool_info
  → policy callback
  → guard/handler
```

`tool_info` 只在 callback 返回前有效，policy 不得保存该指针。

示例：

```c
static agent_policy_decision_t smart_home_policy(
    const agent_policy_request_t *request,
    void *user_data)
{
    const agent_tool_info_t *info = request->tool_info;

    (void)user_data;
    if (!info) {
        return AGENT_POLICY_DENY;
    }

    if (info->group_id == CADDONS_TOOL_MCP &&
        (info->flags & AGENT_TOOL_FLAG_SIDE_EFFECT) != 0u) {
        return AGENT_POLICY_REQUIRE_CONFIRM;
    }

    return AGENT_POLICY_ALLOW;
}
```

policy 必须组合使用来源、风险和精确工具规则，不能仅凭 `group_id` 全量放行。例如 Node 和
MCP 的 READ\_ONLY 工具可默认允许，SIDE\_EFFECT 工具可受 enabled、用户确认或 allowlist
控制，带 `AGENT_TOOL_FLAG_REQUIRES_CONFIRM` 的工具默认拒绝或进入确认流程。addons 的
`CADDONS_TOOL_RISK_DANGEROUS` 在注册进 core 时必须映射成相应 flags，不能只留在 catalog。

`category_id` 不进入默认授权判断。它可以帮助 UI 筛选和日志聚合，但 category 由应用定义，
且远端 metadata 最终仍需本地映射，不能作为安全属性使用。

## 六、UI、手机 App 与持久化映射

### 6.1 UI view model

cAGENT 自省返回通用 registry 信息，addons catalog 返回远程生命周期信息，smart\_home 返回
产品显示元数据。管理面需要按 public name 合并：

```text
cAGENT agent_tool_info_t
  name/group_id/category_id/flags/schema/timeout/enabled
                         +
cagent_addons remote view
  origin/route_id/source/online/connection_gen/inflight/state
                         +
smart_home metadata
  label/category_text/default_enabled
```

`group_id` 用于 Local/Node/MCP 顶层分流，`category_id` 用于 Query/Control/Skill 二级展示，
但两者都不能取代 addons catalog：core 不知道远程 source、online、route、inflight 和连接
代际。

### 6.2 对外 JSON

内部 C API 使用数值 group，手机 App 和持久化文件同时输出稳定字符串：

```json
{
  "name": "node_living_sensor_get_temperature",
  "origin": "node",
  "group_id": 10,
  "category": "query",
  "category_id": 1,
  "enabled": true,
  "llm_visible": true,
  "risk": "read_only",
  "online": true
}
```

外部消费者优先使用 `origin` 和 `category` 字符串；`group_id`、`category_id` 用于诊断。
不得要求手机端硬编码数字才能解析协议，未知 origin/category 应显示为 `other` 或
`uncategorized`，而不是错误映射为 local/query。

### 6.3 policy 持久化

持久化以工具名和来源字符串为稳定 key，不保存 registry index：

```json
{
  "version": 1,
  "remote_tool_defaults": {
    "node": true,
    "mcp": false
  },
  "tool_overrides": {
    "node_living_sensor_set_fan": false
  }
}
```

动态工具未上线时保留 override；工具重新发现并完成注册后，由 agent worker 按 public name
应用。远程工具 descriptor、online、connection generation 和 pending invoke 不持久化。

## 七、与 tool provider 的边界

必须区分两个方向：

```text
provider discovery：外部 provider → cAGENT
registry introspection：cAGENT → UI / policy / exporter
```

当前全量注册方案下，`agent_tool_list()` 只返回已经进入 cAGENT registry 的工具，这就是
当前对模型和执行链有效的工具集合。

未来采用懒加载 tool provider 后，不自动扩展本 API 的语义。未 materialize 到 registry 的
provider 工具是否可见，应由新的 provider catalog API 或 core materialization 方案另行设计。
不能让 `agent_tool_list()` 有时返回 registry、有时隐式触发网络发现。

## 八、安全边界

1. 自省 API 是进程内公共 API，不代表所有信息可直接暴露给网络客户端；
2. 手机管理接口必须认证，并根据角色过滤非 LLM-visible、危险或内部工具；
3. description/schema 可能来自远端，输出 JSON/UI 前仍需长度限制和转义；
4. `group_id` 由可信 glue 设置，但不能替代 provider token、route identity 和 allowlist；
5. `category_id` 只影响展示，远端建议值必须经本地映射，禁止用于授权；
6. 禁止通过详情 API暴露函数地址、user\_data、token、endpoint 凭据或完整敏感结果；
7. 对外工具执行必须走 policy/guard，不因客户端先查询过详情而获得执行授权。

## 九、实施方案

### 9.1 依赖顺序

实施按以下依赖顺序进行：

```text
步骤 0：冻结 API 和 group/category/flags contract
  ↓
步骤 1：cAGENT registry 只读自省
  ↓
步骤 2：policy request 携带 tool_info
  ↓
步骤 3：cagent_addons group/category 接线与回归
  ↓
步骤 4：smart_home 管理面接入
  ↓
步骤 5：Host + Goldfish/真机验收和文档对齐
```

步骤 1、2 属于 cAGENT 通用 core 变更；步骤 3、4 才解释 0/10/20 的项目语义。不能先让
smart\_home UI 依赖尚未冻结的临时结构，也不能在 core API 中 include cagent\_addons 头文件。

### 9.2 步骤 0：冻结契约

本步骤只修改设计文档和测试预期，不修改运行行为：

1. 确认枚举返回全部已注册工具，包括 disabled 和非 LLM-visible；
2. 确认容量不足返回 `AGENT_ERROR_LIMIT`，同时 `count` 返回真实总数；
3. 确认字符串为借用指针，异步使用必须由应用深拷贝；
4. 冻结 LOCAL/NODE/MCP 为 0/10/20，不引入 0/1/2 的第二套编码；
5. 冻结 `group_id` 表示应用定义的生命周期/来源分组；
6. 冻结 `category_id` 表示应用定义的展示分类，0 表示未分类；
7. 冻结 `flags` 表示 core 通用可见性和风险，policy 不依赖 category 授权；
8. 确认本期不增加 registry lock、change watcher 和 execute-by-name。

验收门：`tools.h` 和 `policy.h` 拟新增注释没有所有权、并发或返回值的未决语义。

### 9.3 步骤 1：实现 cAGENT 只读自省

#### 9.3.1 公共头文件

修改 `packages/cAGENT/include/cagent/tools.h`：

1. 在 `agent_tool_t` 中增加 `uint16_t category_id`，0 表示未分类；
2. 在 `agent_tool_t` 后增加 `agent_tool_info_t`，同时返回 group/category/flags；
3. 在 enabled 查询接口附近增加 `agent_tool_list()` 和 `agent_tool_get_info()`；
4. 写全 count-only、容量不足、枚举范围、借用字符串和串行访问契约；
5. 不把内部 `agent_tool_entry_t`、call count、execute 或 user\_data 放进公共结构。

该步骤不改变已有函数签名，但会扩展公开结构 `agent_tool_t`。当前仓库使用源码级静态构建，
全量重编即可；所有调用方必须继续使用零初始化或指定字段初始化，禁止依赖结构体大小或位置
初始化。若未来发布共享库，需要按 ABI 规则升级版本。

#### 9.3.2 registry 实现

修改 `packages/cAGENT/src/tools/tools_internal.h`，增加内部转换函数：

```c
void agent_tool_entry_fill_info(const agent_tool_entry_t *entry,
                                agent_tool_info_t *info);
```

修改 `packages/cAGENT/src/tools/tool_registry.c`：

1. 实现 `agent_tool_entry_fill_info()`，统一复制 group/category/flags 等定义字段并计算 enabled；
2. `agent_tool_list()` 直接读取固定 `tools[]` 和 `tool_count`，不分配内存；
3. count-only 不访问 items；容量不足只写入边界内元素；
4. `agent_tool_get_info()` 复用现有 `agent_tool_registry_find_const()`；
5. 查询函数不得修改 schema dirty 状态、call count 或 registry generation；
6. 不返回数组 entry 地址。

无需修改 cAGENT NuttX `Makefile`：实现仍位于已有 `tool_registry.c`。也无需增加 Kconfig，API
只使用已有 `CAGENT_MAX_TOOLS` 上限。

#### 9.3.3 建立 core host 测试入口

cAGENT 当前没有独立 tests 目录。建议新增：

```text
packages/cAGENT/tests/
├── CMakeLists.txt
└── test_tool_introspection.c
```

修改 `packages/cAGENT/CMakeLists.txt`：

```cmake
option(CAGENT_BUILD_TESTS "Build cAGENT host tests" OFF)

if(CAGENT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
```

`test_tool_introspection.c` 使用 dummy handler 注册不同 group/category、disabled 和非
LLM-visible 工具，
覆盖 §10.1 的全部边界。测试不依赖 cagent\_addons，确保 core API 可以独立验证。

验收门：host Debug `-Wall -Wextra -Werror` 构建通过，自省测试通过，原 cagent\_addons host
构建仍能把 cAGENT 作为 subdirectory 引入。cagent\_addons 配置时显式保持
`CAGENT_BUILD_TESTS=OFF`，避免重复注册测试目标；如需要固定该行为，可在
`packages/cagent_addons/CMakeLists.txt` 的 `add_subdirectory(cAGENT)` 前设置 cache option。

### 9.4 步骤 2：把同一份工具信息传给 policy

修改 `packages/cAGENT/include/cagent/policy.h`：

- 在 `agent_policy_request_t` 增加 `const agent_tool_info_t *tool_info`；
- 注释明确只在 callback 期间有效，callback 不得保存；
- 保留 tool\_call，policy 仍从中读取 call id 和 arguments。

修改 `packages/cAGENT/src/tools/tool_guard.c`：

1. 把 `check_policy()` 参数扩展为当前 `agent_tool_entry_t *entry`；
2. 使用 `agent_tool_entry_fill_info()` 构造栈上 info；
3. 在调用 callback 前设置 `policy_request.tool_info = &info`；
4. 必须使用 execute 路径已经查到的 entry，不再次按名称 lookup；
5. policy 返回后不再使用 callback 可能保存的任何地址。

建议新增 `packages/cAGENT/tests/test_tool_policy_info.c`，覆盖：

- callback 收到的 name/group/category/flags/enabled 与当前 entry 一致；
- 名称伪装为 `node_*` 但 group=0 时仍按 LOCAL 处理；
- group=20 且 SIDE\_EFFECT 时可以返回 REQUIRE\_CONFIRM；
- policy 拒绝后 handler 没有执行；
- 未注册和 disabled 工具不会错误进入 policy callback。

这是 `agent_policy_request_t` 的 ABI 扩展。当前项目使用源码级静态库，完整重编即可；如果
未来发布共享库，需要按项目 ABI 规则升级版本。

验收门：原 policy 测试和 ReAct 工具执行不变；新增 callback 能直接使用 tool\_info，不需要
通过 user\_data 回查 agent。

### 9.5 步骤 3：核对 cagent\_addons 来源与展示分类接线

本步骤不改变协议线格式，也不改变 0/10/20 数值：

1. 保持 `packages/cagent_addons/include/cagent_addons/remote_tool.h` 中的
   `caddons_tool_origin_t`；
2. 核对 `packages/cagent_addons/src/glue/remote_tool.c` 注册时始终执行
   `tool.group_id = descriptor.origin`，并复制已经过本地映射的 `descriptor.category_id`；
3. Node gateway 只能生成 `CADDONS_TOOL_NODE`，MCP bridge 只能生成
   `CADDONS_TOOL_MCP`；
4. JSON、OpenClaw 和 MCP 远端 metadata 中即使出现 group/origin 字段也必须忽略；
5. 远端 category 只能作为建议，由 gateway/bridge 的应用映射转换；未知值写 0；
6. transport 更换不改变 origin，例如 MQTT Node 仍是 group 10。

修改现有 `packages/cagent_addons/tests/test_remote_tool_lifecycle.c`：

- mutation 注册完成后通过 `agent_tool_get_info()` 验证 Node group=10 和映射后的 category；
- 后续加入 MCP 测试时验证 group=20，未知 category 回落为 0；
- disable、重连替换和 unregister 后，自省结果与 catalog 生命周期一致；
- catalog 的 route/online/inflight 仍只由 `caddons_remote_catalog_list()` 返回。

根据实现情况补充 `test_node_gateway.c`，验证 Node 上报内容不能影响 origin。测试源已在现有
`packages/cagent_addons/tests/CMakeLists.txt` 中，无需新增测试目标即可先完成 Node 覆盖。

验收门：现有 6 组 cagent\_addons host 测试全部通过，Node 端到端注册后的 cAGENT info 中
group 固定为 10，category 只能是本地允许值或 0。

### 9.6 步骤 4：smart\_home 管理面接入

步骤 4 应在 smart\_home Node/MCP adapter 拥有 catalog 后实施，避免先写只支持静态工具的
“动态 UI”。建议新增应用层 snapshot 模块：

```text
demos/smart_home/src/agent/
├── smart_home_tool_catalog.c
└── smart_home_tool_catalog.h
```

该模块职责：

1. 只能由 agent worker 调用 `agent_tool_list()`；
2. 将 name、label、description 等 UI 所需文本深拷贝到有界 view model；
3. 以 public name 合并 cAGENT info、本地功能元数据和 addons remote view；
4. 将 group 0/10/20 映射为 LOCAL/NODE/MCP，将 category 映射为应用显示栏目；
5. 不把 execute/user\_data、token 和未脱敏 endpoint 放进 view model；
6. snapshot 完成后才交给 LVGL 或手机通信线程。

需要修改：

- `demos/smart_home/src/agent/smart_home_agent.h/.c`
  - 暴露应用层工具 snapshot 请求；
  - 注册 smart\_home policy callback；
  - policy 使用 `request->tool_info->group_id` 和 flags；
- `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c`
  - Tool Access 从静态 9 项改为 snapshot 驱动；
  - disabled 工具仍显示并允许重新启用；
  - 顶层按 Local/Node/MCP 分组，组内按 Query/Control/Skill/Uncategorized 分类；
- `demos/smart_home/src/ui/lvgl/smart_home_lvgl.h`
  - 将固定 9 项控件容量改为 `CAGENT_MAX_TOOLS` 或应用自有明确上限；
  - UI 只保存自己的深拷贝和控件引用；
- `demos/smart_home/src/tools/smart_home_tools.c`
  - 使用完整注册或应用 helper，保持 group 0，并显式写入 category；
- `demos/smart_home/src/skills/smart_home_skills.c`
  - `read_skill` 保持 group 0，显式写入 Skill category；
- `demos/smart_home/src/agent/smart_home_agent.h/.c` 中的功能分类类型
  - 将 `SMART_HOME_TOOL_GROUP_*` 重命名为 `SMART_HOME_TOOL_CATEGORY_*`；
  - 删除与 registry 重复的分类事实，显示 label 等产品元数据仍留在应用层；
- `demos/smart_home/CMakeLists.txt`、`demos/smart_home/Makefile`
  - 若新增 `smart_home_tool_catalog.c`，同步加入 CMake/Make 源文件列表；
- `demos/smart_home/config/policy.example.json`
  - 来源默认策略使用 `local/node/mcp` 字符串；
  - 精确 override 使用 public name，不保存 registry index。

手机 App 接口不直接返回 `agent_tool_info_t` 指针。设备端应用把 snapshot 编码为有版本 JSON，
并在输出时把 group/category 分别映射为 `origin`/`category` 字符串。

验收门：本地 9 工具、Node 工具和 MCP 工具能在同一管理页显示；动态上下线后刷新正确；
policy 和 UI 都不通过名称前缀决定来源。

### 9.7 步骤 5：文档、构建与交付

对齐以下文档：

- `docs/design/cagent-addons-design-rev2.md`
  - 保留来源 0/10/20；
  - 把“UI 由静态表和 glue catalog 合并”更新为 core 自省 + catalog 扩展状态；
- `docs/plans/tool-access-control-plan.md`
  - 将“第一阶段只使用 9 项静态表”标记为已被动态管理需求扩展；
- `docs/HANDOVER.md`
  - 记录新增 API、线程契约和测试命令；
- cAGENT 公共头注释
  - 与本文所有权和并发语义保持一致。

验证顺序：

```text
1. cAGENT host 自省/policy 单测
2. cagent_addons 全部 host 回归和真实 loopback
3. smart_home host 可编译部分或 mock app 测试
4. Goldfish smart_home 完整固件构建
5. Goldfish/真机 Node 上下线、UI 和 policy 手工验收
```

Goldfish 成功标准必须包含最终 `#### build completed successfully`，不能只以某个静态库编译
成功代替完整固件链接。

### 9.8 涉及文件总表

| 类型      | 文件                                                           | 变更                           |
| ------- | ------------------------------------------------------------ | ---------------------------- |
| 修改      | `packages/cAGENT/include/cagent/tools.h`                     | category 字段、info 类型、list/get API 和契约 |
| 修改      | `packages/cAGENT/src/tools/tools_internal.h`                 | entry → info 内部转换声明          |
| 修改      | `packages/cAGENT/src/tools/tool_registry.c`                  | 实现自省 API                     |
| 修改      | `packages/cAGENT/include/cagent/policy.h`                    | policy request 增加 tool\_info |
| 修改      | `packages/cAGENT/src/tools/tool_guard.c`                     | 将当前 entry info 传给 policy     |
| 修改      | `packages/cAGENT/CMakeLists.txt`                             | 增加可选 host tests 入口           |
| 新增      | `packages/cAGENT/tests/CMakeLists.txt`                       | core host 测试目标               |
| 新增      | `packages/cAGENT/tests/test_tool_introspection.c`            | 自省边界测试                       |
| 新增      | `packages/cAGENT/tests/test_tool_policy_info.c`              | policy group/flags 测试        |
| 修改      | `packages/cagent_addons/include/cagent_addons/remote_tool.h` | descriptor 增加通用 category\_id，冻结 origin |
| 修改      | `packages/cagent_addons/src/glue/remote_tool.c`              | 动态注册写 group/category          |
| 修改      | `packages/cagent_addons/tests/test_remote_tool_lifecycle.c`  | Node/MCP group/category 自省断言 |
| 修改      | `packages/cagent_addons/tests/test_node_gateway.c`           | 拒绝远端覆盖 origin、校验 category 映射 |
| 可能修改    | `packages/cagent_addons/CMakeLists.txt`                      | 嵌套构建时固定关闭 cAGENT 自有测试        |
| 新增      | `demos/smart_home/src/agent/smart_home_tool_catalog.c/.h`    | 合并后的应用 view model            |
| 修改      | `demos/smart_home/src/agent/smart_home_agent.c/.h`           | snapshot、policy 与分类命名        |
| 修改      | `demos/smart_home/src/tools/smart_home_tools.c`              | 本地工具显式 category 注册           |
| 修改      | `demos/smart_home/src/skills/smart_home_skills.c`            | read\_skill 显式 category 注册     |
| 修改      | `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c`    | 动态 Tool Access UI            |
| 修改      | `demos/smart_home/src/ui/lvgl/smart_home_lvgl.h`             | 有界动态工具控件状态                   |
| 修改      | `demos/smart_home/CMakeLists.txt`、`Makefile`                 | 接入新增 catalog 源文件             |
| 修改      | `demos/smart_home/config/policy.example.json`                | 来源默认与精确 override 格式          |
| 修改      | rev2、tool access、HANDOVER 文档                                 | 统一最终结论和实施状态                  |

`packages/cAGENT/Makefile`、cAGENT Kconfig 和板级 defconfig 原则上不需要修改：每个注册
工具只增加一个 `uint16_t category_id`，通常会利用 `group_id` 后已有的对齐空隙，不增加新的
动态容量；最终仍以 host `sizeof` 检查和 Goldfish map/heap 实测为准。smart\_home 继续使用既定
的 `CAGENT_MAX_TOOLS`。若实测 view model 增加明显应用
内存，再在 smart\_home 应用配置中单独设置上限，不应改变 core 工具容量语义。

### 9.9 建议提交边界

为便于回归和 review，建议拆成四次提交：

1. `feat(cagent): add tool category and read-only introspection`
   - core category、info/list/get 和独立测试；
2. `feat(cagent): expose tool metadata to policy`
   - policy request、guard 和 policy 测试；
3. `test(cagent-addons): verify remote tool origin groups`
   - addons group 契约及回归；
4. `feat(smart-home): build dynamic tool management view`
   - snapshot、LVGL、持久化策略和应用文档。

每次提交都应保持 host 测试通过；第 4 次提交还必须完成 Goldfish 固件构建。不要把 JSON
持久化读写实现、手机网络 API 或 provider 懒发现混入这四次提交。

## 十、测试与验收

### 10.1 cAGENT 自省

| 用例                      | 预期                                            |
| ----------------------- | --------------------------------------------- |
| 空 registry count-only   | `AGENT_OK`，count=0                            |
| items=NULL 且 capacity>0 | `AGENT_ERROR_INVALID`                         |
| capacity 足够             | 返回全部工具和真实 count                               |
| capacity 不足             | 填满 capacity，count 返回总数，返回 `AGENT_ERROR_LIMIT` |
| disabled 工具             | 仍在列表中，enabled=0                               |
| 非 LLM-visible 工具        | 仍在列表中，flags 保持原值                              |
| 按名称查询                   | metadata、group、category、flags、timeout、enabled 正确 |
| simple 注册                 | group=0、category=0                              |
| 未知名称                    | `AGENT_ERROR_NOTFOUND`                        |
| 注销工具                    | count 减少，按名查询 NOTFOUND                        |
| set\_enabled            | info.enabled 与 schema/执行状态一致                  |

### 10.2 group、category 与 policy

| 用例                        | 预期                             |
| ------------------------- | ------------------------------ |
| 本地简单注册                    | group\_id=0                    |
| Node 动态注册                 | group\_id=10                   |
| MCP 动态注册                  | group\_id=20                   |
| 本地 Query 工具               | category\_id=1                |
| 本地 Control 工具             | category\_id=2                |
| 本地 Skill 工具               | category\_id=3                |
| 远端未知分类                   | category\_id=0，UI 显示 Uncategorized |
| 名称伪装为 `node_*` 的本地工具      | 仍按 group\_id=0 处理              |
| Node 改用 MQTT transport    | 仍按 group\_id=10 处理             |
| MCP side-effect           | policy 可根据 group+flags 要求确认或拒绝 |
| category=CONTROL + READ\_ONLY | policy 仍按 READ\_ONLY 处理，不从 category 推断风险 |
| callback 保存 tool\_info 指针 | 文档和测试辅助代码禁止此用法                 |

### 10.3 smart\_home/UI

- 本地、Node、MCP 三类工具均可显示；
- 同一来源下可按 Query/Control/Skill/Uncategorized 展示；
- disabled 工具不会从管理页消失，可重新启用；
- Node 下线后 cAGENT registry 与 addons catalog 状态按生命周期更新；
- 持久化 override 在工具重连注册后重新应用；
- UI 和手机端不使用 registry index 作为身份；
- 日志不出现 execute/user\_data 地址和任何凭据。

## 十一、非目标

本设计不包含：

- tool provider 懒发现；
- MCP exporter 的网络协议和认证；
- public `execute_by_name()`；
- registry 变化订阅或 watcher；
- core 对 group 自动授权或批量启停；
- core 定义或解释应用 category 枚举；
- core 根据 category 自动授权、确认或推导 flags；
- core registry 并发锁；
- provider instance id、route id 或在线状态进入 `agent_tool_info_t`；
- 工具调用统计 API。

## 十二、结论

本项目冻结三个正交维度：`group_id` 是应用定义的**生命周期/来源分组**，smart\_home 使用
LOCAL/NODE/MCP=0/10/20；`category_id` 是应用定义的**展示分类**，0 表示未分类；`flags` 是
cAGENT core 通用的**可见性与风险属性**。core 只存储并只读返回 group/category，不理解
这些数字的业务含义，也不从 category 推导安全决策。

新增 `agent_tool_list()`、`agent_tool_get_info()` 和 policy `tool_info` 后，smart\_home 的
LVGL、手机 App、持久化策略与远程工具管理可以围绕 cAGENT 中的真实工具集合工作，不再依赖
名称前缀猜测来源，也无需暴露 registry 内部对象。这是当前全量动态注册方案下足够小、边界
清晰且可向未来 exporter/provider 演进的公共能力。
