# smart\_home\_config\_store 方案文档

> 状态：2026-08-06，已按实施前评审修订。
> 本文档定义 smart\_home 应用层**统一 JSON 配置存取模块** `smart_home_config_store.c`
> 的目标、设计决策、API 与实施计划。
>
> 本期适用范围：`/data/smart_home/` 下 5 类非敏感持久化文件（backends / settings /
> state / policy / timers）。`sessions.json` 是后续能力：它依赖 cAGENT 先提供
> session export/import，届时复用本 store 的文件层，但不阻塞本期实施。

***

## 一、目标与结论

### 1.1 目标

补齐 README 已知限制（"暂无持久化"）：设备重启后恢复模型配置、设备状态、
工具策略与定时器。统一实现 JSON 配置的**加载 / 校验 / 原子写 / 损坏处置**，
避免各类文件重复实现文件 IO 骨架。会话恢复留待 cAGENT session API 落地后接入。

### 1.2 结论

- **方案 A（通用框架）**：`smart_home_config_store.c` 只做"JSON 存取 + 版本检查 +
  原子写 + 受调用方策略控制的故障处置"通用骨架，字段语义由各调用方定义。
- 纯应用层模块，**不碰 cAGENT**（cAGENT 的 `agent_config_load` 是 key=value 格式，
  不解析 JSON，不适用）。
- 依赖 `cJSON`（`CONFIG_NETUTILS_CJSON=y` 已在 defconfig 开启）。
- `secrets.json` 不入 store 常规机制（密钥隔离、无默认回退、单独加载）。P0 必须先
  移除源码中的默认密钥，并将已有暴露密钥轮换。

***

## 二、动机与现状

### 2.1 现状（代码事实）

- `demos/smart_home/config/` 已有 5 个非敏感 example 模板和 `secrets.example.json`
  （通用规则已定义：
  version / 上限 / 原子写 / 损坏回退 / 未知字段告警 / 密钥禁日志），**但无任何
  加载/保存实现**。
- 模型配置 `smart_home_model_config_t`（[smart\_home\_agent.h:13-24](demos/smart_home/src/agent/smart_home_agent.h#L13-L24)）
  与后端预设 `smart_home_llm_backend_preset_t`（[smart\_home\_backends.h:16-25](demos/smart_home/src/config/smart_home_backends.h#L16-L25)）
  均为**编译期常量 / 运行时内存**，重启丢失。
- 现有文件 IO 零散：`smart_home_skill_loader.c` 用 `fopen` 读 Skill、
  `smart_home_wifi.c` 读 `/data/wapi.conf`——各自为政，无统一骨架。
- `CONFIG_NETUTILS_CJSON=y` 已在 goldfish defconfig（已核实）。

### 2.2 为什么现在做

- backends.json（可写回预设库）已定：新增后端 = 编辑 JSON + 刷新，不重编译——
  需要 store 的**可写回**能力落地。
- 会话持久化（session-persistence-plan.md）将在 cAGENT export/import 完成后，需要
  `sessions.json` 的读写。
- 工具开关（policy.json）与设备状态（state.json）跨重启恢复是任务 E 安全增强
  与演示完整性的支撑。

***

## 三、设计决策

### 3.1 方案 A：通用框架（采用）

| 方案          | 结构                      | 优劣                    |
| ----------- | ----------------------- | --------------------- |
| **A. 通用框架** | 一个 store + N 个字段校验器（回调） | N 类文件共用原子写/恢复骨架，规则不重复 |
| B. 每文件独立函数  | N 个 load/save           | 简单直接，但原子写/恢复复制 N 遍    |

各类文件的"加载→校验→按策略恢复、保存→原子写"骨架相同，差异只在字段与安全策略——
用"校验回调 + 字段解析回调"抽象出来，一份骨架服务所有文件（与 config/README
"通用规则"天然对应）。

### 3.2 API 形态（半 A 半 B 的折中，采用）

store 提供通用骨架 + 每文件薄封装：

```c
/* smart_home_config_store.h */

/* 校验回调：应用层解析 cJSON 对象，返回 AGENT_OK 或错误。 */
typedef int (*smart_home_config_validate_fn)(const cJSON *root,
                                             void *user_data);

/* 默认工厂：构造调用方唯一的内存默认值，返回的对象由调用者释放。 */
typedef cJSON *(*smart_home_config_default_fn)(void *user_data);

typedef enum {
    SMART_HOME_CONFIG_RECOVER_DEFAULT, /* 使用内存默认值，保留坏文件 */
    SMART_HOME_CONFIG_REJECT,          /* 不提供结果，由调用方禁用功能 */
} smart_home_config_recovery_t;

/* 通用加载：读文件 → cJSON 解析 → 校验 version → 调 validate。
 * 失败时按 recovery 决定是否调用默认工厂；绝不覆盖原文件。
 * 成功返回 cJSON *（调用者释放）。 */
int smart_home_config_store_load(const char *path,
                                 smart_home_config_default_fn make_default,
                                 smart_home_config_recovery_t recovery,
                                 smart_home_config_validate_fn validate,
                                 void *user_data,
                                 cJSON **out_root,
                                 char *error, size_t error_size);

/* 通用保存：原子写（临时文件 + fsync + rename） */
int smart_home_config_store_save(const char *path,
                                 const cJSON *root);

/* 每文件薄封装（backends 为例）：
 *   int smart_home_config_backends_load(cJSON **out_root, char *err, size_t);
 *   int smart_home_config_backends_save(const cJSON *root);
 * 内部调 store_load/store_save + 各自 validate + 各自内存默认工厂。 */
```

**理由**：纯通用回调化（每文件只传 validate）会把字段解析逻辑打散；薄封装让
每文件的 validate + 默认值集中一处，又复用 store 骨架——折中最优。

### 3.3 内置默认值放哪

每个文件的默认值由**各模块的内存默认工厂**构造，不堆在 store，也不以第二份
静态 JSON 字符串重复表达业务默认值：

```c
/* backends 模块：从现有 g_llm_presets[] 构造，避免两套默认值漂移。 */
static cJSON *smart_home_backends_make_default(void *user_data);

/* device 模块：复用 smart_home_device_init() 的三设备业务默认值。 */
static cJSON *smart_home_state_make_default(void *user_data);
```

非安全文件加载失败（文件缺失/损坏/版本不符）时，store 由调用方的恢复策略决定
是否使用该默认值。这样 `g_llm_presets[]`、`smart_home_device_init()` 和落盘回退
只有一个业务默认来源；store 仍保持通用。

### 3.4 cJSON 所有权

- `store_load` 成功返回 `cJSON *`（堆分配），**调用者** **`cJSON_Delete`** **释放**。
- 失败返回 NULL，`error` 填原因。
- store 内部不持有 cJSON——无生命周期泄漏。

### 3.5 原子写实现

```
1. 在**同一目录、同一文件系统**创建带单调 generation 的临时文件
   `"<path>.tmp.<generation>"`，避免两个写者共享固定 `.tmp` 名称。
2. 循环处理 short write / `EINTR`，完整写入 JSON，再 `fflush` 与 `fsync` 临时文件。
3. `rename` 临时文件 → 目标文件（原子替换）；平台支持时再 `fsync` 目录，保证断电后
   目录项持久化。
4. 任一步失败仅清理本次可确认归属的临时文件，始终保留原目标文件；启动时只清理
   可识别的陈旧 `.tmp.<generation>` 文件，不自动覆盖损坏的配置。
```

与 config/README 通用规则一致（临时文件 + 刷新 + 原子 rename）。

### 3.6 并发与锁

配置访问的并发来源：LVGL 主线程（Settings 页）、agent worker、Node worker（读取
policy），以及之后的状态/定时器回调。

| 方案 | 做法 | 结论 |
| --- | --- | --- |
| store 内置互斥锁 | 所有 load/save 加锁 | 锁不住调用方持有的 cJSON，也不能解决业务状态快照一致性。 |
| **单一 config writer（采用）** | 业务线程只更新内存状态并标脏/入队；唯一 writer 取稳定快照，序列化并原子写。 | 写入顺序清晰，消除临时文件竞争和 LVGL/agent 直接并发写。 |

**采用单一 config writer**：启动加载仍在 init 单线程完成；运行期的 UI、agent、Node
回调不得直接调用 `store_save`，而是投递到 config writer。`agent_mutex` 仅用于 cAGENT
模型/工具注册表，不得包裹文件 I/O 或复用为配置锁。设备与定时器模块各自提供
短持有锁的 snapshot/restore/dirty 接口；writer 在锁外执行 JSON 序列化、`fsync` 与
`rename`，避免慢盘 I/O 阻塞业务线程。

### 3.7 保存时机

| 文件                  | 保存时机                               |
| ------------------- | ---------------------------------- |
| settings / backends | 用户改配置 / 新增预设时（写回）                  |
| state               | **节流写**（状态变化频繁，延迟 1s 合并写 或 退出时写）   |
| policy              | 工具开关变化时                            |
| timers              | 定时器增删时                             |
| sessions（后续）     | 每次 `agent_run` 后（配合 cAGENT export） |

state 必须节流：设备开关频繁，不能每次写盘（Flash 磨损 + IO 开销）。

***

## 四、文件接入点与故障策略

| 文件 | 运行时路径 | 校验要点 | 加载失败策略 | 写回时机 |
| --- | --- | --- | --- | --- |
| backends.json | `/data/smart_home/backends.json` | `backend_id` 唯一、匹配 `^[a-z0-9_-]+$` 且 ≤32；数组 ≤ `CONFIG_SMART_HOME_MAX_BACKENDS`（8）；host/path/port/model 复用 `smart_home_model_config_validate` | 使用当前全部内置 preset（DeepSeek/Kimi/Qwen/OpenAI/Custom）；保留坏文件 | 新增、编辑或删除预设 |
| settings.json | `/data/smart_home/settings.json` | `active_backend_id` 必须存在于有效 backend，或为空（空表示默认） | 使用内存默认选择；保留坏文件 | 切换后端 |
| state.json | `/data/smart_home/state.json` | 设备 id 正数且唯一；亮度 0–100；温度 16–30；mode/fan_speed 枚举 | 使用 `smart_home_device_init()` 的业务默认；保留坏文件 | 节流合并写 |
| policy.json | `/data/smart_home/policy.json` | 本地工具键属于已知 9 工具；远程来源仅 `{node,mcp}`；未知安全字段拒绝 | **fail closed**：远程副作用工具默认禁用，本地按最小安全基线；保留坏文件 | 工具开关变化 |
| timers.json | `/data/smart_home/timers.json` | 条数 ≤ 上限；`due_epoch` 为绝对时间；定义 missed 标记 | 空定时器；保留坏文件 | 定时器增删 |
| sessions.json（后续） | `/data/smart_home/sessions.json` | 由 cAGENT export/import 契约定义 | 跳过恢复并新建会话；保留坏文件 | 每次 `agent_run` 后 |

**接入顺序**（与比赛优先级）：P0 secrets → P1 store → P2 settings/backends → P3 policy
→ P4 state/timers → P5 sessions。Node/MCP 首次发现前必须完成 policy 加载并应用默认策略，
不得让远程工具因异步加载短暂处于启用状态。

***

## 五、对现有代码的改动

| 文件                                                         | 改动                                                             |
| ---------------------------------------------------------- | -------------------------------------------------------------- |
| `demos/smart_home/src/config/smart_home_config_store.h/.c` | **新增**：store 骨架、config writer 与 5 个薄封装                         |
| `demos/smart_home/src/config/smart_home_secrets.h/.c`      | **新增（P0）**：仅加载敏感配置；无默认回退、禁日志                         |
| `demos/smart_home/src/config/smart_home_backends.c`        | 数据源从 `g_llm_presets[]` 改为"JSON 预设 + 内置兜底合并"                    |
| `demos/smart_home/src/agent/smart_home_agent.c`            | init 按依赖顺序加载 policy/settings/backends/state；后续 `agent_run` 后存 sessions |
| `demos/smart_home/src/agent/smart_home_agent.h`            | 配置加载结果挂进 `smart_home_agent_app_t`                              |
| `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c`  | 下拉数据源接 backends.json；保存写回                                      |
| `demos/smart_home/src/device/smart_home_device.c`          | state.json 的 snapshot/restore/dirty 接口与节流写接入                    |
| `demos/smart_home/src/skills/smart_home_skills.c`          | 工具开关初始化接 policy.json；远程发现前应用策略                         |
| `demos/smart_home/src/agent/smart_home_tools.c`            | timers 的 snapshot/restore/dirty 接口，供 writer 在锁外落盘              |
| `demos/smart_home/Kconfig`                                 | 新增 `CONFIG_SMART_HOME_MAX_BACKENDS` 等上限配置                      |
| `demos/smart_home/config/`                                 | 更新 secrets 契约；`sessions.example.json` 留待 session API 完成后新增  |

***

## 六、安全

1. **P0：先迁移 secrets**。新增专用 secrets loader，schema 以 `backend_id → api_key`
   映射表示模型密钥；Node/MCP token 保持独立命名空间。它不使用 `config_store`、不提供
   example 回退、不回写、不打印值。删除源码内置 API key，并轮换曾出现在源码或日志中的密钥。
2. **权限边界**：`secrets.json` 仅允许演示/Goldfish 环境明文后备；真机优先接芯片安全
   存储。缺失某项密钥时只禁用对应 backend/provider，不影响本地智能家居。
3. **sessions.json 不含密钥**：用户对话内容按 state.json 同级（非敏感但需权限）。
4. **未知字段**：非安全字段告警忽略；安全相关字段（如 policy 的远程来源）拒绝。
5. **日志**：不打印配置全文、不打印 api\_key/token/Authorization。

***

## 七、测试用例

| 用例                                   | 预期                                     |
| ------------------------------------ | -------------------------------------- |
| 文件不存在 | 按文件恢复策略使用内存默认，或禁用对应功能；不创建文件 |
| 文件损坏（非法 JSON） | 记录原因、保留原文件；按文件恢复策略处理，绝不启动时覆盖 |
| 文件 version 不符 | 视为损坏，按文件恢复策略处理 |
| 字段超上限（backends > 8） | 整个文件校验失败，不悄悄截断字段；按恢复策略处理 |
| policy.json 缺失/损坏 | 远程副作用工具保持禁用，Node/MCP 发现后不短暂放开 |
| secrets.json 缺失/字段为空 | 只禁用关联 backend/provider；没有默认密钥或 example 回退 |
| 原子写中断（模拟） | 目标文件保持上次完整版本；陈旧专属临时文件可清理 |
| backends 写回 → 重载                     | 新增预设可读回，`backend_id` 唯一性保持             |
| settings.active\_backend\_id 指向不存在后端 | 回退默认 backend，error 提示                  |
| state 设备 id 重复                       | 校验失败，拒绝加载                              |
| sessions export→save→load→import 往返  | 会话一致（配合 session-persistence-plan）      |
| 并发保存（UI + worker） | 两方只标脏/入队，writer 顺序写入；不借用 agent\_mutex |

测试放在 `demos/smart_home/` 的 host 测试风格（若有），或随 cagent\_addons
tests 模式（链接真实代码 + mock）。

***

## 八、分期实施

| 阶段                                   | 内容                                                      | 依赖              |
| ------------------------------------ | ------------------------------------------------------- | --------------- |
| **P0** secrets 迁移 | 专用 loader、按 `backend_id` 的密钥映射、移除源码默认 key、轮换暴露 key | 无 |
| **P1** store 基础 | `config_store.h/.c`：load/save、唯一临时文件、版本/校验/恢复策略、config writer 与 host 单元测试 | P0 |
| **P2** settings + backends | 薄封装、smart\_home 装配、LVGL 下拉数据源 | P1 |
| **P3** policy | fail-closed 策略、工具开关与 Node/MCP 首次发现顺序 | P1 |
| **P4** state + timers | 设备/定时器 snapshot、restore、dirty 与节流写 | P1 |
| **P5** sessions | 配合 cAGENT export/import（session-persistence-plan P1/P2） | P1 + session 内核 API |

***

## 九、非目标

1. 不把 secrets 纳入普通 JSON store（独立策略，见安全节）。
2. 不做多用户/多家庭配置隔离（比赛范围外）。
3. 不做配置版本迁移（只接受 version 1，未知版本拒绝——config/README 已定）。
4. 不做跨设备配置同步（各设备本地持久化）。
