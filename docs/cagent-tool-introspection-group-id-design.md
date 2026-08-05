# cAGENT 工具来源分组与只读自省 API 设计

> 状态：设计冻结草案，尚未实现公共 API。
> 适用范围：`packages/cAGENT`、`packages/cagent_addons`、`demos/smart_home`。
> 目标版本：全量注册本地、Node、MCP 工具的当前方案。

## 一、背景与问题

cAGENT 已提供工具注册、注销、启用和禁用能力，内部 registry 也保存工具数量、名称、
description、schema、flags、`group_id` 和 timeout。但公共 API 当前只能按名称查询 enabled，
应用不能通过 cAGENT 公共接口枚举已注册工具或查看工具定义。

在只有 9 个静态本地工具时，smart_home 可以维护静态工具访问表。引入 Node/MCP 动态工具、
工具策略持久化、LVGL 动态管理页和手机 App 后，应用需要知道 cAGENT 中**实际生效的工具
集合**，继续拼接本地静态表和每个 provider 私有目录会产生以下问题：

- UI、持久化配置和 registry 可能出现工具集合或 enabled 状态不一致；
- 每增加一种动态来源都要增加一套特殊枚举逻辑；
- policy 若根据 `node_`、`mcp_` 前缀判断来源，容易把命名习惯误当安全边界；
- 未来 MCP exporter 和诊断接口缺少稳定的只读元数据入口。

因此，本设计冻结两个相关但相互独立的契约：

1. `agent_tool_t.group_id` 在本项目中表示**工具来源类别**；
2. cAGENT 增加受控的只读工具自省 API，供应用管理面读取 registry 的真实状态。

## 二、设计原则

1. **cAGENT 保持通用**：core 只存储和返回 `group_id`，不解释 Node/MCP 数字语义。
2. **来源由可信注册方确定**：远端节点或 MCP server 不得自行声明 group；gateway/glue 在
   注册时根据可信接入路径赋值。
3. **来源、功能和风险正交**：`group_id` 不替代 QUERY/CONTROL/SKILL 分类，也不替代
   READ_ONLY/SIDE_EFFECT/REQUIRES_CONFIRM flags。
4. **只读自省不等于执行入口**：本期不增加 `execute_by_name()`，外部调用仍必须经过正常
   policy、guard、参数上限和 timeout 链。
5. **不暴露 registry 内部地址**：公共 API 不返回 `agent_tool_entry_t *`，不暴露
   `execute` 函数指针和 `user_data`。
6. **遵守现有串行模型**：`agent_run()`、registry mutation、enabled 修改和自省由应用的
   agent worker 串行化；本设计不借机给 core 增加全局 registry mutex。

## 三、group_id 语义

### 3.1 cAGENT core 通用契约

cAGENT 中的定义继续保持：

```c
uint16_t group_id; /* 应用层定义的分组 ID，0 = 默认组 */
```

core 不定义 `AGENT_TOOL_GROUP_NODE` 或 `AGENT_TOOL_GROUP_MCP`，也不根据 group 自动执行
policy、批量启停或 schema 过滤。这样其他 cAGENT 应用仍可把 group 用作插件域、租户、
业务模块或其他应用自定义分类。

### 3.2 smart_home + cagent_addons 来源编码

本项目冻结以下来源编码：

```c
typedef enum {
    CADDONS_TOOL_LOCAL = 0,
    CADDONS_TOOL_NODE  = 10,
    CADDONS_TOOL_MCP   = 20,
} caddons_tool_origin_t;
```

| group_id | 来源 | 注册方 | 说明 |
|---:|---|---|---|
| `0` | LOCAL | smart_home | 本地业务工具；也是 cAGENT 默认组 |
| `10` | NODE | cagent_addons Node glue | 来自 OpenClaw Node 的远程工具 |
| `20` | MCP | cagent_addons MCP glue | 来自主机 sidecar 的 MCP 工具 |

不采用 `0/1/2`，因为 smart_home 当前功能分类已使用 QUERY=0、CONTROL=1、SKILL=2；复用同一
数值会造成“来源”和“功能”在日志、policy 与 UI 代码中混淆。`0/10/20` 不增加任何存储
成本，并为代码审查提供明显的语义边界。

`group_id` 表示协议/能力来源，不表示 transport：Node 从 WS 改为 MQTT 后仍然是 NODE=10；
MCP sidecar 从 plain HTTP 升级为 TLS 后仍然是 MCP=20。

### 3.3 与功能分类、风险属性的关系

同一个工具同时具有三类属性：

```text
origin    = LOCAL / NODE / MCP           ← group_id
function  = QUERY / CONTROL / SKILL      ← smart_home 应用元数据
risk      = READ_ONLY / SIDE_EFFECT / ...← AGENT_TOOL_FLAG_*
```

例如：

```text
get_home_status                      origin=LOCAL function=QUERY   risk=READ_ONLY
node_sensor_get_temperature          origin=NODE  function=QUERY   risk=READ_ONLY
mcp_homeassistant_set_switch         origin=MCP   function=CONTROL risk=SIDE_EFFECT
```

建议 smart_home 后续把 `SMART_HOME_TOOL_GROUP_QUERY/CONTROL/SKILL` 重命名为
`SMART_HOME_TOOL_FUNCTION_*` 或 `SMART_HOME_TOOL_CATEGORY_*`，避免与 cAGENT `group_id`
同名但不同义。功能分类仍可由本地静态表或远程 descriptor 扩展元数据提供。

### 3.4 注册规则

本地 9 个工具通过 `agent_register_tool_simple()` 注册时，临时 `agent_tool_t` 被清零，
`group_id` 自然为 0，符合 LOCAL 约定；本期无需仅为了显式赋值而全部切换完整注册 API。

Node/MCP 动态 glue 必须使用完整的 `agent_register_tool()`，并设置：

```c
tool.group_id = (uint16_t)entry->descriptor.origin;
```

远端输入只能提供 command、description、schema、risk 等受限 metadata，不能覆盖 `origin`。
来源由 Node gateway 或 MCP bridge 根据进入 catalog 的可信路径填写。

### 3.5 名称前缀的定位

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
    uint32_t flags;
    uint32_t timeout_ms;

    int enabled;
} agent_tool_info_t;
```

字段语义：

| 字段 | 语义 |
|---|---|
| `name` | registry 唯一工具名，也是持久化策略的稳定 key |
| `description` | 注册时提供的工具说明，可为 NULL |
| `input_schema_json` | 注册时提供的 JSON Schema，可为 NULL |
| `group_id` | 应用定义的分组；smart_home 中表示来源类别 |
| `flags` | `AGENT_TOOL_FLAG_*` 原始组合，包含可见性和风险属性 |
| `timeout_ms` | 工具自身配置值；0 表示使用 agent 默认 tool timeout |
| `enabled` | 由 DISABLED flag 计算出的便捷状态，1=启用、0=禁用 |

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

当前 smart_home 工具上限计划为 24，可以在 agent worker 或应用 view model 中使用有界数组：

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

| 返回值 | 含义 |
|---|---|
| `AGENT_OK` | 查询成功，`info` 已填写 |
| `AGENT_ERROR_INVALID` | agent、name 或 info 为空 |
| `AGENT_ERROR_NOTFOUND` | registry 中没有该工具 |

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

当前 cAGENT registry 没有内部锁，自省接口与现有注册、注销、set_enabled 一样，不提供并发
mutation 安全保证。smart_home 必须采用：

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
MCP 的 READ_ONLY 工具可默认允许，SIDE_EFFECT 工具可受 enabled、用户确认或 allowlist
控制，带 `AGENT_TOOL_FLAG_REQUIRES_CONFIRM` 的工具默认拒绝或进入确认流程。addons 的
`CADDONS_TOOL_RISK_DANGEROUS` 在注册进 core 时必须映射成相应 flags，不能只留在 catalog。

## 六、UI、手机 App 与持久化映射

### 6.1 UI view model

cAGENT 自省返回通用 registry 信息，addons catalog 返回远程生命周期信息，smart_home 返回
产品显示元数据。管理面需要按 public name 合并：

```text
cAGENT agent_tool_info_t
  name/group_id/flags/schema/timeout/enabled
                         +
cagent_addons remote view
  origin/route_id/source/online/connection_gen/inflight/state
                         +
smart_home metadata
  label/function/category/default_enabled
```

`group_id` 足以做 Local/Node/MCP 顶层分流，但不能取代 addons catalog：core 不知道远程
source、online、route、inflight 和连接代际。

### 6.2 对外 JSON

内部 C API 使用数值 group，手机 App 和持久化文件同时输出稳定字符串：

```json
{
  "name": "node_living_sensor_get_temperature",
  "origin": "node",
  "group_id": 10,
  "enabled": true,
  "llm_visible": true,
  "risk": "read_only",
  "online": true
}
```

外部消费者优先使用 `origin`；`group_id` 用于诊断。不得要求手机端硬编码 10/20 才能解析
协议，未知 origin 应显示为 `other` 而不是错误映射为 local。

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
5. 禁止通过详情 API暴露函数地址、user_data、token、endpoint 凭据或完整敏感结果；
6. 对外工具执行必须走 policy/guard，不因客户端先查询过详情而获得执行授权。

## 九、实施方案

### 9.1 依赖顺序

实施按以下依赖顺序进行：

```text
步骤 0：冻结 API 和 group contract
  ↓
步骤 1：cAGENT registry 只读自省
  ↓
步骤 2：policy request 携带 tool_info
  ↓
步骤 3：cagent_addons group 接线与回归
  ↓
步骤 4：smart_home 管理面接入
  ↓
步骤 5：Host + Goldfish/真机验收和文档对齐
```

步骤 1、2 属于 cAGENT 通用 core 变更；步骤 3、4 才解释 0/10/20 的项目语义。不能先让
smart_home UI 依赖尚未冻结的临时结构，也不能在 core API 中 include cagent_addons 头文件。

### 9.2 步骤 0：冻结契约

本步骤只修改设计文档和测试预期，不修改运行行为：

1. 确认枚举返回全部已注册工具，包括 disabled 和非 LLM-visible；
2. 确认容量不足返回 `AGENT_ERROR_LIMIT`，同时 `count` 返回真实总数；
3. 确认字符串为借用指针，异步使用必须由应用深拷贝；
4. 冻结 LOCAL/NODE/MCP 为 0/10/20，不引入 0/1/2 的第二套编码；
5. 冻结 `group_id` 只表示来源类别，功能分类和 risk 分开；
6. 确认本期不增加 registry lock、change watcher 和 execute-by-name。

验收门：`tools.h` 和 `policy.h` 拟新增注释没有所有权、并发或返回值的未决语义。

### 9.3 步骤 1：实现 cAGENT 只读自省

#### 9.3.1 公共头文件

修改 `packages/cAGENT/include/cagent/tools.h`：

1. 在 `agent_tool_t` 后增加 `agent_tool_info_t`；
2. 在 enabled 查询接口附近增加 `agent_tool_list()` 和 `agent_tool_get_info()`；
3. 写全 count-only、容量不足、枚举范围、借用字符串和串行访问契约；
4. 不把内部 `agent_tool_entry_t`、call count、execute 或 user_data 放进公共结构。

该步骤只增加 API，不改变已有结构字段和函数签名，现有调用方保持源码兼容。

#### 9.3.2 registry 实现

修改 `packages/cAGENT/src/tools/tools_internal.h`，增加内部转换函数：

```c
void agent_tool_entry_fill_info(const agent_tool_entry_t *entry,
                                agent_tool_info_t *info);
```

修改 `packages/cAGENT/src/tools/tool_registry.c`：

1. 实现 `agent_tool_entry_fill_info()`，统一复制定义字段并计算 enabled；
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

`test_tool_introspection.c` 使用 dummy handler 注册本地、disabled 和非 LLM-visible 工具，
覆盖 §10.1 的全部边界。测试不依赖 cagent_addons，确保 core API 可以独立验证。

验收门：host Debug `-Wall -Wextra -Werror` 构建通过，自省测试通过，原 cagent_addons host
构建仍能把 cAGENT 作为 subdirectory 引入。cagent_addons 配置时显式保持
`CAGENT_BUILD_TESTS=OFF`，避免重复注册测试目标；如需要固定该行为，可在
`packages/cagent_addons/CMakeLists.txt` 的 `add_subdirectory(cAGENT)` 前设置 cache option。

### 9.4 步骤 2：把同一份工具信息传给 policy

修改 `packages/cAGENT/include/cagent/policy.h`：

- 在 `agent_policy_request_t` 增加 `const agent_tool_info_t *tool_info`；
- 注释明确只在 callback 期间有效，callback 不得保存；
- 保留 tool_call，policy 仍从中读取 call id 和 arguments。

修改 `packages/cAGENT/src/tools/tool_guard.c`：

1. 把 `check_policy()` 参数扩展为当前 `agent_tool_entry_t *entry`；
2. 使用 `agent_tool_entry_fill_info()` 构造栈上 info；
3. 在调用 callback 前设置 `policy_request.tool_info = &info`；
4. 必须使用 execute 路径已经查到的 entry，不再次按名称 lookup；
5. policy 返回后不再使用 callback 可能保存的任何地址。

建议新增 `packages/cAGENT/tests/test_tool_policy_info.c`，覆盖：

- callback 收到的 name/group/flags/enabled 与当前 entry 一致；
- 名称伪装为 `node_*` 但 group=0 时仍按 LOCAL 处理；
- group=20 且 SIDE_EFFECT 时可以返回 REQUIRE_CONFIRM；
- policy 拒绝后 handler 没有执行；
- 未注册和 disabled 工具不会错误进入 policy callback。

这是 `agent_policy_request_t` 的 ABI 扩展。当前项目使用源码级静态库，完整重编即可；如果
未来发布共享库，需要按项目 ABI 规则升级版本。

验收门：原 policy 测试和 ReAct 工具执行不变；新增 callback 能直接使用 tool_info，不需要
通过 user_data 回查 agent。

### 9.5 步骤 3：核对 cagent_addons 来源接线

本步骤不改变协议线格式，也不改变 0/10/20 数值：

1. 保持 `packages/cagent_addons/include/cagent_addons/remote_tool.h` 中的
   `caddons_tool_origin_t`；
2. 核对 `packages/cagent_addons/src/glue/remote_tool.c` 注册时始终执行
   `tool.group_id = descriptor.origin`；
3. Node gateway 只能生成 `CADDONS_TOOL_NODE`，MCP bridge 只能生成
   `CADDONS_TOOL_MCP`；
4. JSON、OpenClaw 和 MCP 远端 metadata 中即使出现 group/origin 字段也必须忽略；
5. transport 更换不改变 origin，例如 MQTT Node 仍是 group 10。

修改现有 `packages/cagent_addons/tests/test_remote_tool_lifecycle.c`：

- mutation 注册完成后通过 `agent_tool_get_info()` 验证 Node group=10；
- 后续加入 MCP 测试时验证 group=20；
- disable、重连替换和 unregister 后，自省结果与 catalog 生命周期一致；
- catalog 的 route/online/inflight 仍只由 `caddons_remote_catalog_list()` 返回。

根据实现情况补充 `test_node_gateway.c`，验证 Node 上报内容不能影响 origin。测试源已在现有
`packages/cagent_addons/tests/CMakeLists.txt` 中，无需新增测试目标即可先完成 Node 覆盖。

验收门：现有 6 组 cagent_addons host 测试全部通过，Node 端到端注册后的 cAGENT info 中
group 固定为 10。

### 9.6 步骤 4：smart_home 管理面接入

步骤 4 应在 smart_home Node/MCP adapter 拥有 catalog 后实施，避免先写只支持静态工具的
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
4. 将 group 0/10/20 映射为 LOCAL/NODE/MCP；
5. 不把 execute/user_data、token 和未脱敏 endpoint 放进 view model；
6. snapshot 完成后才交给 LVGL 或手机通信线程。

需要修改：

- `demos/smart_home/src/agent/smart_home_agent.h/.c`
  - 暴露应用层工具 snapshot 请求；
  - 注册 smart_home policy callback；
  - policy 使用 `request->tool_info->group_id` 和 flags；
- `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c`
  - Tool Access 从静态 9 项改为 snapshot 驱动；
  - disabled 工具仍显示并允许重新启用；
  - 顶层按 Local/Node/MCP 分组；
- `demos/smart_home/src/ui/lvgl/smart_home_lvgl.h`
  - 将固定 9 项控件容量改为 `CAGENT_MAX_TOOLS` 或应用自有明确上限；
  - UI 只保存自己的深拷贝和控件引用；
- `demos/smart_home/src/tools/smart_home_tools.c`
  - 本地工具继续使用 simple 注册，测试确认 group 0；
- `demos/smart_home/src/agent/smart_home_agent.h/.c` 中的功能分类类型
  - 可把 `SMART_HOME_TOOL_GROUP_*` 重命名为 `SMART_HOME_TOOL_FUNCTION_*`；
- `demos/smart_home/CMakeLists.txt`、`demos/smart_home/Makefile`
  - 若新增 `smart_home_tool_catalog.c`，同步加入 CMake/Make 源文件列表；
- `demos/smart_home/config/policy.example.json`
  - 来源默认策略使用 `local/node/mcp` 字符串；
  - 精确 override 使用 public name，不保存 registry index。

手机 App 接口不直接返回 `agent_tool_info_t` 指针。设备端应用把 snapshot 编码为有版本 JSON，
并在输出时把 group 映射为 `origin` 字符串。

验收门：本地 9 工具、Node 工具和 MCP 工具能在同一管理页显示；动态上下线后刷新正确；
policy 和 UI 都不通过名称前缀决定来源。

### 9.7 步骤 5：文档、构建与交付

对齐以下文档：

- `docs/cagent-addons-design-rev2.md`
  - 保留来源 0/10/20；
  - 把“UI 由静态表和 glue catalog 合并”更新为 core 自省 + catalog 扩展状态；
- `docs/tool-access-control-plan.md`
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

| 类型 | 文件 | 变更 |
|---|---|---|
| 修改 | `packages/cAGENT/include/cagent/tools.h` | info 类型、list/get API 和契约 |
| 修改 | `packages/cAGENT/src/tools/tools_internal.h` | entry → info 内部转换声明 |
| 修改 | `packages/cAGENT/src/tools/tool_registry.c` | 实现自省 API |
| 修改 | `packages/cAGENT/include/cagent/policy.h` | policy request 增加 tool_info |
| 修改 | `packages/cAGENT/src/tools/tool_guard.c` | 将当前 entry info 传给 policy |
| 修改 | `packages/cAGENT/CMakeLists.txt` | 增加可选 host tests 入口 |
| 新增 | `packages/cAGENT/tests/CMakeLists.txt` | core host 测试目标 |
| 新增 | `packages/cAGENT/tests/test_tool_introspection.c` | 自省边界测试 |
| 新增 | `packages/cAGENT/tests/test_tool_policy_info.c` | policy group/flags 测试 |
| 核对/可能修改 | `packages/cagent_addons/include/cagent_addons/remote_tool.h` | 冻结 origin 0/10/20 和注释 |
| 核对/可能修改 | `packages/cagent_addons/src/glue/remote_tool.c` | 动态注册写 group_id |
| 修改 | `packages/cagent_addons/tests/test_remote_tool_lifecycle.c` | Node/MCP group 自省断言 |
| 修改 | `packages/cagent_addons/tests/test_node_gateway.c` | 拒绝远端覆盖 origin 的测试 |
| 可能修改 | `packages/cagent_addons/CMakeLists.txt` | 嵌套构建时固定关闭 cAGENT 自有测试 |
| 新增 | `demos/smart_home/src/agent/smart_home_tool_catalog.c/.h` | 合并后的应用 view model |
| 修改 | `demos/smart_home/src/agent/smart_home_agent.c/.h` | snapshot、policy 与分类命名 |
| 修改 | `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c` | 动态 Tool Access UI |
| 修改 | `demos/smart_home/src/ui/lvgl/smart_home_lvgl.h` | 有界动态工具控件状态 |
| 修改 | `demos/smart_home/CMakeLists.txt`、`Makefile` | 接入新增 catalog 源文件 |
| 修改 | `demos/smart_home/config/policy.example.json` | 来源默认与精确 override 格式 |
| 修改 | rev2、tool access、HANDOVER 文档 | 统一最终结论和实施状态 |

`packages/cAGENT/Makefile`、cAGENT Kconfig 和板级 defconfig 原则上不需要修改：core 没有新增
运行时容量，smart_home 仍使用既定的 `CAGENT_MAX_TOOLS`。若实测 view model 增加明显应用
内存，再在 smart_home 应用配置中单独设置上限，不应改变 core 工具容量语义。

### 9.9 建议提交边界

为便于回归和 review，建议拆成四次提交：

1. `feat(cagent): add read-only tool introspection`
   - core info/list/get 和独立测试；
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

| 用例 | 预期 |
|---|---|
| 空 registry count-only | `AGENT_OK`，count=0 |
| items=NULL 且 capacity>0 | `AGENT_ERROR_INVALID` |
| capacity 足够 | 返回全部工具和真实 count |
| capacity 不足 | 填满 capacity，count 返回总数，返回 `AGENT_ERROR_LIMIT` |
| disabled 工具 | 仍在列表中，enabled=0 |
| 非 LLM-visible 工具 | 仍在列表中，flags 保持原值 |
| 按名称查询 | metadata、group、flags、timeout、enabled 正确 |
| 未知名称 | `AGENT_ERROR_NOTFOUND` |
| 注销工具 | count 减少，按名查询 NOTFOUND |
| set_enabled | info.enabled 与 schema/执行状态一致 |

### 10.2 group 与 policy

| 用例 | 预期 |
|---|---|
| 本地简单注册 | group_id=0 |
| Node 动态注册 | group_id=10 |
| MCP 动态注册 | group_id=20 |
| 名称伪装为 `node_*` 的本地工具 | 仍按 group_id=0 处理 |
| Node 改用 MQTT transport | 仍按 group_id=10 处理 |
| MCP side-effect | policy 可根据 group+flags 要求确认或拒绝 |
| callback 保存 tool_info 指针 | 文档和测试辅助代码禁止此用法 |

### 10.3 smart_home/UI

- 本地、Node、MCP 三类工具均可显示；
- disabled 工具不会从管理页消失，可重新启用；
- Node 下线后 cAGENT registry 与 addons catalog 状态按生命周期更新；
- 持久化 override 在工具重连注册后重新应用；
- UI 和手机端不使用 registry index 作为身份；
- 日志不出现 execute/user_data 地址和任何凭据。

## 十一、非目标

本设计不包含：

- tool provider 懒发现；
- MCP exporter 的网络协议和认证；
- public `execute_by_name()`；
- registry 变化订阅或 watcher；
- core 对 group 自动授权或批量启停；
- core registry 并发锁；
- provider instance id、route id 或在线状态进入 `agent_tool_info_t`；
- 工具调用统计 API。

## 十二、结论

本项目将 `group_id` 统一用于工具**来源类别**，冻结 LOCAL/NODE/MCP 为 0/10/20；本地功能
分类和风险属性保持独立。cAGENT core 仍只提供通用存储与只读返回，不理解这些数字的业务
含义。

新增 `agent_tool_list()`、`agent_tool_get_info()` 和 policy `tool_info` 后，smart_home 的
LVGL、手机 App、持久化策略与远程工具管理可以围绕 cAGENT 中的真实工具集合工作，不再依赖
名称前缀猜测来源，也无需暴露 registry 内部对象。这是当前全量动态注册方案下足够小、边界
清晰且可向未来 exporter/provider 演进的公共能力。
