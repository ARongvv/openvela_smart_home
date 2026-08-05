# smart_home_config_store 方案文档

> 状态：2026-08-05，基于方案评审讨论落文。
> 本文档定义 smart_home 应用层**统一 JSON 配置存取模块** `smart_home_config_store.c`
> 的目标、设计决策、API 与实施计划。
>
> 适用范围：`/data/smart_home/` 下 6 类持久化文件（backends / settings / state /
> policy / timers / sessions），对应 `demos/smart_home/config/` 下的 example 模板。
> 与 `docs/design/session-persistence-plan.md`（cAGENT session export/import）配套：
> sessions.json 的读写由本 store 承担，序列化由 cAGENT 承担。

---

## 一、目标与结论

### 1.1 目标

补齐 README 已知限制（"暂无持久化"）：设备重启后恢复模型配置、设备状态、
工具策略、定时器与会话。统一实现 JSON 配置的**加载 / 校验 / 原子写 / 损坏回退**，
避免 6 类文件各自重复实现文件 IO 骨架。

### 1.2 结论

- **方案 A（通用框架）**：`smart_home_config_store.c` 只做"JSON 存取 + 版本检查 +
  原子写 + 损坏回退"通用骨架，字段语义由各调用方通过**校验回调**定义。
- 纯应用层模块，**不碰 cAGENT**（cAGENT 的 `agent_config_load` 是 key=value 格式，
  不解析 JSON，不适用）。
- 依赖 `cJSON`（`CONFIG_NETUTILS_CJSON=y` 已在 defconfig 开启）。
- secrets.json 不入 store 常规机制（密钥隔离，单独策略）。

---

## 二、动机与现状

### 2.1 现状（代码事实）

- `demos/smart_home/config/` 已有 6 个 example 模板 + README（通用规则已定义：
  version / 上限 / 原子写 / 损坏回退 / 未知字段告警 / 密钥禁日志），**但无任何
  加载/保存实现**。
- 模型配置 `smart_home_model_config_t`（[smart_home_agent.h:13-24](demos/smart_home/src/agent/smart_home_agent.h#L13-L24)）
  与后端预设 `smart_home_llm_backend_preset_t`（[smart_home_backends.h:16-25](demos/smart_home/src/config/smart_home_backends.h#L16-L25)）
  均为**编译期常量 / 运行时内存**，重启丢失。
- 现有文件 IO 零散：`smart_home_skill_loader.c` 用 `fopen` 读 Skill、
  `smart_home_wifi.c` 读 `/data/wapi.conf`——各自为政，无统一骨架。
- `CONFIG_NETUTILS_CJSON=y` 已在 goldfish defconfig（已核实）。

### 2.2 为什么现在做

- backends.json（可写回预设库）已定：新增后端 = 编辑 JSON + 刷新，不重编译——
  需要 store 的**可写回**能力落地。
- 会话持久化（session-persistence-plan.md）需要 sessions.json 的读写。
- 工具开关（policy.json）与设备状态（state.json）跨重启恢复是任务 E 安全增强
  与演示完整性的支撑。

---

## 三、设计决策

### 3.1 方案 A：通用框架（采用）

| 方案 | 结构 | 优劣 |
|------|------|------|
| **A. 通用框架** | 一个 store + N 个字段校验器（回调） | 6 类文件共用原子写/回退骨架，规则不重复 |
| B. 每文件独立函数 | 6 个 load/save | 简单直接，但原子写/回退复制 6 遍 |

6 类文件的"加载→校验→回退、保存→原子写"是完全相同的骨架，差异只在字段——
用"校验回调 + 字段解析回调"抽象出来，一份骨架服务所有文件（与 config/README
"通用规则"天然对应）。

### 3.2 API 形态（半 A 半 B 的折中，采用）

store 提供通用骨架 + 每文件薄封装：

```c
/* smart_home_config_store.h */

/* 校验回调：应用层解析 cJSON 对象，返回 AGENT_OK 或错误 */
typedef int (*smart_home_config_validate_fn)(const cJSON *root,
                                             void *user_data);

/* 通用加载：读文件 → cJSON 解析 → 校验 version → 调 validate
 * 失败回退内置默认 JSON（由调用方提供），成功返回 cJSON *（调用者释放） */
int smart_home_config_store_load(const char *path,
                                 const char *default_json,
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
 * 内部调 store_load/store_save + 各自 validate + 各自内置默认 */
```

**理由**：纯通用回调化（每文件只传 validate）会把字段解析逻辑打散；薄封装让
每文件的 validate + 默认值集中一处，又复用 store 骨架——折中最优。

### 3.3 内置默认值放哪

每个文件的默认值 = **编译期静态 JSON 字符串**，放在各自模块（不堆在 store）：

```c
/* backends 模块 */
static const char g_backends_default_json[] =
    "{\"version\":1,\"backends\":[...内置 2 个兜底预设...]}";
```

store 加载失败（文件缺失/损坏/版本不符）时用它。理由：默认值贴近各模块、
可裁剪、store 保持通用。

### 3.4 cJSON 所有权

- `store_load` 成功返回 `cJSON *`（堆分配），**调用者 `cJSON_Delete` 释放**。
- 失败返回 NULL，`error` 填原因。
- store 内部不持有 cJSON——无生命周期泄漏。

### 3.5 原子写实现

```
1. 写临时文件 "<path>.tmp"（同目录）
2. fsync 临时文件
3. rename 临时文件 → 目标文件（原子替换）
4. 失败清理临时文件，保留原文件
```

与 config/README 通用规则一致（临时文件 + 刷新 + 原子 rename）。

### 3.6 并发与锁

配置访问的并发来源：LVGL 主线程（Settings 页）、agent worker（agent_run 后存
sessions）、node worker（可能读 policy）。

| 方案 | 做法 | 结论 |
|------|------|------|
| 方案 1：store 内置互斥锁 | 所有 load/save 加锁 | 简单，但调用方拿到 cJSON 后仍需锁保护（锁不住外部持有的指针） |
| **方案 2：约定单 worker 访问（采用）** | 加载在 `agent_app_init`（单线程）；保存集中在 UI 线程 / agent worker；`agent_mutex` 已存在（node gateway 接入时引入） | 与现有"agent_mutex 串行化 registry"一致；配置写回走 UI 线程 |

**采用方案 2**：复用已有 `agent_mutex`（smart_home_agent.h 中 Node gateway 接入
已引入），配置加载在 init 单线程，保存集中在 UI/worker，不在 store 内加锁。

### 3.7 保存时机

| 文件 | 保存时机 |
|------|---------|
| settings / backends | 用户改配置 / 新增预设时（写回） |
| state | **节流写**（状态变化频繁，延迟 1s 合并写 或 退出时写） |
| policy | 工具开关变化时 |
| timers | 定时器增删时 |
| sessions | 每次 `agent_run` 后（配合 cAGENT export） |

state 必须节流：设备开关频繁，不能每次写盘（Flash 磨损 + IO 开销）。

---

## 四、6 类文件接入点

| 文件 | 运行时路径 | validate 要点 | 默认值 | 写回时机 |
|------|-----------|--------------|--------|---------|
| backends.json | `/data/smart_home/backends.json` | `backend_id` 唯一 + `^[a-z0-9_-]+$` ≤32；`backends` 数组 ≤ `CONFIG_SMART_HOME_MAX_BACKENDS`（8）；host/path/port/model 复用 `smart_home_model_config_validate` 规则 | 内置 DeepSeek + Custom | 新增预设时 |
| settings.json | `/data/smart_home/settings.json` | `active_backend_id` 必须存在于 backends 或为空（空 = 用默认） | `{"active_backend_id":"deepseek"}` | 切换后端时 |
| state.json | `/data/smart_home/state.json` | 设备 id 正数唯一；亮度 0-100；温度 16-30；mode/fan_speed 枚举 | 内置 3 设备（同 example） | 节流 |
| policy.json | `/data/smart_home/policy.json` | `local_tools` 键 ∈ 9 工具名；`remote_tool_defaults` 键 ∈ {node, mcp} | 全部 true | 开关变化时 |
| timers.json | `/data/smart_home/timers.json` | 记录数 ≤ 上限；`due_epoch` 绝对时间；过期策略（missed 标记） | `{"version":1,"timers":[]}` | 定时器增删时 |
| sessions.json | `/data/smart_home/sessions.json` | 由 cAGENT export/import 契约（version 1、messages 数组、role/tool_calls 边界） | 空 messages | 每次 agent_run 后 |

**接入顺序**（与比赛优先级）：policy → settings/backends → state → timers → sessions。

---

## 五、对现有代码的改动

| 文件 | 改动 |
|------|------|
| `demos/smart_home/src/config/smart_home_config_store.h/.c` | **新增**：store 骨架 + 6 个薄封装 |
| `demos/smart_home/src/config/smart_home_backends.c` | 数据源从 `g_llm_presets[]` 改为"JSON 预设 + 内置兜底合并" |
| `demos/smart_home/src/agent/smart_home_agent.c` | init 加载 policy/settings/backends/state；`agent_run` 后存 sessions |
| `demos/smart_home/src/agent/smart_home_agent.h` | 配置加载结果挂进 `smart_home_agent_app_t` |
| `demos/smart_home/src/ui/lvgl/smart_home_lvgl_settings.c` | 下拉数据源接 backends.json；保存写回 |
| `demos/smart_home/src/device/smart_home_device.c` | state.json 读写接入 |
| `demos/smart_home/src/skills/smart_home_skills.c` | 工具开关初始化接 policy.json |
| `demos/smart_home/Kconfig` | 新增 `CONFIG_SMART_HOME_MAX_BACKENDS` 等上限配置 |
| `demos/smart_home/config/` | 已有 example 模板；`sessions.example.json` 待加 |

---

## 六、安全

1. **secrets.json 不入 store 常规机制**：API key / shared token / service token
   只经 secrets 路径（独立加载、不回退到 example、禁日志）——config/README 已定。
2. **sessions.json 不含密钥**：用户对话内容按 state.json 同级（非敏感但需权限）。
3. **未知字段**：非安全字段告警忽略；安全相关字段（如 policy 的远程来源）拒绝。
4. **日志**：不打印配置全文、不打印 api_key/token/Authorization。

---

## 七、测试用例

| 用例 | 预期 |
|------|------|
| 文件不存在 | 回退内置默认，返回 OK（无错误） |
| 文件损坏（非法 JSON） | 回退内置默认，error 记录原因，原文件保留 |
| 文件 version 不符 | 拒绝，回退默认 |
| 字段超上限（backends > 8） | 校验失败，回退默认或拒绝该字段 |
| 原子写中断（模拟） | 目标文件保持上次完整版本 |
| backends 写回 → 重载 | 新增预设可读回，`backend_id` 唯一性保持 |
| settings.active_backend_id 指向不存在后端 | 回退默认 backend，error 提示 |
| state 设备 id 重复 | 校验失败，拒绝加载 |
| sessions export→save→load→import 往返 | 会话一致（配合 session-persistence-plan） |
| 并发保存（UI + worker） | 单 worker 访问约定下无竞争；有竞争时 agent_mutex 保护 |

测试放在 `demos/smart_home/` 的 host 测试风格（若有），或随 cagent_addons
tests 模式（链接真实代码 + mock）。

---

## 八、分期实施

| 阶段 | 内容 | 依赖 |
|------|------|------|
| **P1** store 骨架 | `config_store.h/.c`：load/save/原子写/version/回退 + 单元测试 | 无 |
| **P2** 接入 policy + settings/backends | 薄封装 + smart_home 装配 + LVGL 下拉数据源 | P1 |
| **P3** state + timers | 设备状态节流写、定时器持久化 | P1 |
| **P4** sessions | 配合 cAGENT export/import（session-persistence-plan P1/P2） | P1 + session 方案 |

---

## 九、非目标

1. 不做 secrets 的常规化管理（独立策略，见安全节）。
2. 不做多用户/多家庭配置隔离（比赛范围外）。
3. 不做配置版本迁移（只接受 version 1，未知版本拒绝——config/README 已定）。
4. 不做跨设备配置同步（各设备本地持久化）。
