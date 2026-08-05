# smart\_home Policy 细粒度策略实现与使用方案（复赛任务 E）

> 状态：设计待实施（2026-08-05 已按当前 policy API 复核）。
> 目的：在 smart\_home 应用层接入 cAGENT 的 policy 钩子，实现可配置的
> 工具调用黑白名单与参数级策略，补齐复赛任务 E"自定义命令黑白名单策略"
> 及测试用例要求。
> 与既有能力的关系：`docs/plans/tool-access-control-plan.md`（整工具启停，
> 已实现）是粗粒度开关；本文档是其下的细粒度规则层，两者共用同一条
> 执行链，不互相替代。

## 1. 背景与现状

### 1.1 已有的安全机制（不再重复建设）

| 机制                                                | 位置          | 粒度           |
| ------------------------------------------------- | ----------- | ------------ |
| `AGENT_TOOL_FLAG_DISABLED` + schema 隐身 + guard 拦截 | cAGENT core | 整工具          |
| LVGL 设置页逐工具开关                                     | smart\_home | 整工具（静态 9 项表） |
| 设备参数 clamp（亮度 0-100、温度 16-30）                     | device 模拟层  | 硬编码          |

### 1.2 缺口（已核实）

- `agent_set_policy_callback()` 在 smart\_home 全仓库零调用——cAGENT 的
  应用层策略钩子空转；
- 无用户可配置的规则：不能表达"禁止空调低于 18℃"、"默认禁止远程
  控制类工具"、"禁止运行特定场景"；
- 无自动化安全测试（赛题 E 明确要求"给出测试用例"）。

### 1.3 赛题语境下的"命令"定义

智能家居场景无 shell 命令，"命令黑白名单"在本项目中映射为
**工具调用（tool call）黑白名单**：工具名 + 参数谓词的组合规则。
文件访问权限控制见 §7。

## 2. 设计原则

1. cAGENT core 零修改：只使用 `agent_set_policy_callback()` 公共 API
   （`packages/cAGENT/include/cagent/policy.h`）；工具查找、disabled/容量等基础
   guard 检查后执行 policy，通过才进入 handler。
2. 策略配置是**受信管理员配置**：只能来自编译期静态表或 `/data` 下
   固定管理配置文件；LLM 输出、Skill、node 上报、MCP 文本一律不能
   修改策略（与 `mcp-extension-plan.md` §8 信任边界一致）。
3. 拒绝是结构化 tool error（`AGENT_POLICY_DENY` 由 core 转为
   `policy_denied`），LLM 能读懂“被安全策略阻止”，ReAct 不中断。
   当前回调只返回决策枚举，规则 `id/reason` 只写本地审计日志，
   不声称已进入 core 的 tool error。
4. 默认放行（default-allow）+ 显式 deny 规则；白名单模式
   （default-deny）作为可选开关，用于"演示前锁定"场景。
5. 规则对本地工具与 B/C 远程工具一视同仁：`node_*` / `mcp_*` 前缀
   规则自动覆盖 cagent\_addons 动态注册的工具。

## 3. 规则模型

### 3.1 规则格式

`/data/policy.json`（运行时配置；缺省或解析失败时回退到编译期静态表）：

```json
{
  "version": 1,
  "default_action": "allow",
  "rules": [
    {
      "id": "ac-min-temp",
      "tool": "set_ac",
      "action": "deny",
      "when": {"temperature": {"lt": 18}},
      "reason": "温度低于 18℃ 被安全策略禁止"
    },
    {
      "id": "away-needs-confirm",
      "tool": "run_scene",
      "action": "deny",
      "when": {"scene": {"eq": "away"}},
      "reason": "离家场景需要管理员确认（MVP 阶段拒绝）"
    },
    {
      "id": "no-remote-control-by-default",
      "tool": "node_*_set_*",
      "action": "deny",
      "reason": "远程控制类工具默认关闭，请在策略中显式放行"
    }
  ]
}
```

### 3.2 字段语义

| 字段               | 语义                                              |
| ---------------- | ----------------------------------------------- |
| `tool`           | 精确名或 glob（仅支持 `*` 通配，如 `node_*_set_*`、`mcp_*`）  |
| `action`         | `allow` / `deny`（`confirm` 保留，MVP 等同 deny，见 §6） |
| `when`           | 可选；缺省 = 恒真。键为参数名，值是谓词（见 3.3）                    |
| `reason`         | 拒绝时写入本地审计日志；当前 core tool error 仅返回通用文案 |
| `default_action` | `allow`（默认）/ `deny`（白名单模式，此时规则用 allow 放行）       |

当前 `agent_policy_request_t` 只暴露 `tool_call`，不暴露已注册
`agent_tool_t` 的 flags/group\_id，因此 MVP 不设计 `_flag` 谓词。
远程工具的风险分类可在未来由应用层元数据 resolver 提供，不应读
cAGENT 私有 registry 结构。

### 3.3 参数谓词

| 谓词                                    | 适用         | 语义            |
| ------------------------------------- | ---------- | ------------- |
| `{"lt":x} {"le":x} {"gt":x} {"ge":x}` | 数值参数       | 比较            |
| `{"eq":v}`                            | 数值/字符串/布尔  | 相等            |
| `{"in":[...]}`                        | 枚举         | 属于集合          |

`when` 内多个键为 AND 关系；参数缺失时该键为假。
规则按数组顺序求值，**首个匹配的规则生效**；无匹配走
`default_action`。求值逻辑保持刻意简单，不引入优先级数值、
正则或嵌套布尔表达式。

## 4. 实现设计

### 4.1 模块与接入点

新增 `demos/smart_home/src/agent/smart_home_policy.c/.h`：

```c
typedef struct smart_home_policy_match smart_home_policy_match_t;

/* 装配期调用：注册 cAGENT policy 回调并加载规则 */
int smart_home_policy_init(agent_t *agent);

/* NSH/调试用：重载规则、列出规则 */
int smart_home_policy_reload(void);
int smart_home_policy_list(char *buf, size_t size);

/* 复用同一规则引擎；供 cAGENT callback 与未来 App 手动控制入口调用 */
int smart_home_policy_evaluate_command(const char *operation,
                                       const char *arguments_json,
                                       smart_home_policy_match_t *match);
```

装配顺序（`smart_home_agent.c`）：工具注册完成后、进入主循环前调用
`smart_home_policy_init()` → 内部 `agent_set_policy_callback(agent,
smart_home_policy_decide, ctx)`。`smart_home_policy_decide()` 只负责把 tool call
适配到通用 evaluator，不复制一套规则逻辑。`match` 保留决策、规则 id 和
reason，但 cAGENT callback 仅能将决策枚举返回 core。

### 4.2 回调内部流程

```text
smart_home_policy_decide(request)
  1. request->action != TOOL_CALL → ALLOW
  2. 按序匹配规则（tool glob + when 谓词，参数从 request->tool_call
     ->arguments_json 用 cJSON 解析）
  3. 命中 deny → 记录审计序号、规则 id/reason、工具名与参数摘要
     → 返回 AGENT_POLICY_DENY（core 转为通用 policy_denied 结构化错误）
  4. 命中 allow / 无匹配 → ALLOW / default_action
```

约束：

- 回调在 ReAct loop 线程内同步执行，**禁止阻塞 I/O**——规则必须在
  init/reload 时预编译为内存结构，回调内只做匹配；
- `arguments_json` 解析失败时按"参数不可信"处理：命中任何带 `when`
  的 deny 规则即拒绝（宁可误拒）；无 when 的规则不受影响；
- 审计日志不记录完整参数中的潜在敏感值，只记录键名与摘要。
- `policy_request.session_id/trace_id` 字段当前在 `tool_guard.c` 中未填充，
  不得将其作为审计关联的唯一来源；MVP 使用 policy 模块自增序号，
  若 smart_home worker 已有 run id，再通过应用层上下文附加。

### 4.3 与远程工具（B/C）的协同

- `node_*_set_*` 这类 glob 规则在 node 上线、工具动态注册后**自动
  生效**，无需重启或重载策略——这是本方案对任务 B/C 的关键价值：
  远端工具再多，安全边界不落 LLM；
- policy 判定按精确 tool name + 参数，不依赖 group\_id（与
  `cagent-addons-design-rev2.md` §3.4 的约定一致）。
- glue 虽然保存 `risk` 并在注册时转成 tool flags，policy 公共回调不能
  反查这些 flags。本期使用命名 glob；若将来增加 risk resolver，由 smart_home
  adapter 读 `caddons_remote_catalog_list()` 的应用层 view。

## 5. 使用说明（实施后）

### 5.1 管理员配置

```bash
# QEMU：编辑后推送并热加载
adb push policy.json /data/policy.json
nsh> smart_home policy reload
nsh> smart_home policy list
```

缺省行为：无 `/data/policy.json` 时使用编译期静态表演示三条规则
（空调低温禁止、away 场景拒绝、远程控制默认拒绝）。

### 5.2 用户体验

```text
用户: 把空调调到 12 度
Agent: 这个操作被安全策略阻止了。我可以帮你设到 18℃ 或更高，需要吗？
审计日志: rule=ac-min-temp reason="温度低于 18℃ 被安全策略禁止"
```

### 5.3 演示剧本（复赛 E 展示用）

1. `policy list` 展示当前规则；
2. 触发一条 deny（空调 12℃），展示结构化拒绝与审计日志；
3. `adb push` 删掉该规则 + `policy reload`，同一指令成功——证明
   策略可配置、热加载、不重启；
4. 禁用整工具（LVGL 开关）+ policy 规则同时存在，展示两层粒度
   互不干扰；
5. node 上线，`node_*_set_*` 默认拒绝，修改规则放行
   特定 node 工具后调用成功。

## 6. 边界与已知限制

1. **REQUIRE\_CONFIRM 未实现**：cAGENT MVP 阶段 confirm 等同 deny
   （`policy.h` 注释、capability-gap 3.2）。规则写 `"action":"confirm"`
   时按 deny 处理并在 list 中标注；真正的"弹窗确认后放行"依赖异步
   loop，列为后续演进。
2. 已禁用工具会在 policy 之前被 core 的基础 guard 拦截，policy 不会
   看到该次调用——文档与演示中应表述为两层独立粒度，不做联动。
3. 规则求值是单线程同步的；cAGENT 没有公共 busy 查询 API，
   reload 必须与 `agent_run()` 一样投递到 smart_home 单 worker 串行执行，
   不在网络/UI 线程直接修改规则指针。
4. policy 不校验"规则本身是否合理"（例如把 allow 写成放行一切）——
   配置是管理员职责，系统只保证规则被忠实执行。

## 7. 文件访问权限控制（任务 E 第二项的立场）

本期形式化到最小闭环：

1. skill/policy 文件只从 `/data` 固定路径读取（`res/skills/`、
   `policy.json`），路径为编译期常量，不接受运行时传入的任意路径；
2. skill 加载器拒绝包含 `..` 或绝对路径的文件名（loader 现有解析
   路径上补一行校验）；
3. smart_home 不提供向 `/data` 之外任意写文件的工具或管理接口；
   不实现 POSIX 用户/权限模型（NuttX 单用户语境下不是合适的应用层边界）。

## 8. 测试用例

自动化（host 侧：cAGENT 独立构建 + mock model + 直接驱动 policy
回调，纳入 cagent\_addons/仓库 host 测试体系）：

| #   | 用例                              | 预期                            |
| --- | ------------------------------- | ----------------------------- |
| T1  | 无规则配置                           | 全部工具 ALLOW（default-allow）     |
| T2  | deny 恒真规则（无 when）               | 目标工具 DENY，其余 ALLOW            |
| T3  | 参数谓词 lt/ge/eq/in                | 边界值逐一命中/不命中                   |
| T4  | glob `node_*_set_*`             | 匹配的远程工具 DENY，查询类 ALLOW        |
| T5  | glob `mcp_*_write_*`            | 命名约定下的远程写工具被拦             |
| T6  | 参数 JSON 非法                      | 带 when 的 deny 规则生效（误拒方向）      |
| T7  | default\_action=deny + allow 规则 | 白名单模式：仅放行名单内                  |
| T8  | policy.json 解析失败                | 回退静态表，告警，不崩溃                  |
| T9  | DENY 结果结构                       | LLM 收到通用 `policy_denied`，审计日志含 id/reason |
| T10 | DISABLED 工具 + allow 规则       | 基础 guard 先拦截，policy 回调不执行        |
| T11 | run 与 reload 同时入队          | worker 串行执行，无规则指针竞态            |
| T12 | 审计日志                            | 含审计序号/规则 id/工具名，无敏感值    |

设备端手工验证：§5.3 演示剧本五条。

## 9. 实施步骤与文件清单

| 状态 | 文件                                                      | 内容                             |
| -- | ------------------------------------------------------- | ------------------------------ |
| 新增 | `demos/smart_home/src/agent/smart_home_policy.c/.h`     | 规则解析、预编译、policy 回调、reload/list |
| 修改 | `demos/smart_home/src/agent/smart_home_agent.c`         | 装配期 `smart_home_policy_init()` |
| 修改 | `demos/smart_home/src/app/smart_home_main.c`            | NSH `policy reload/list` 子命令   |
| 新增 | `demos/smart_home/res/policy.example.json`              | 无敏感信息的示例规则                     |
| 修改 | `demos/smart_home/src/skills/smart_home_skill_loader.c` | 文件名 `..`/绝对路径校验（一行级）           |
| 新增 | host 测试（T1-T12）                                         | 复用 cAGENT standalone 构建        |

预计实现量：规则引擎 + 接入 < 400 行 C；host 测试 < 300 行。
与 B/C 无硬依赖，可在当前 P2 核心之后、P3 之前实施；命名 glob
可立即覆盖已动态注册的 Node 工具，risk/flags 谓词留待应用层
元数据 resolver 成熟后再加。

## 10. 非目标

1. 不实现 confirm 弹窗协议（依赖异步 loop，后续演进）；
2. 不做用户/角色/多家庭权限模型；
3. 不做规则的远程下发、版本管理或 LLM 可写的规则接口；
4. 不修改 cAGENT core；不引入新的 JSON 库（复用 cJSON）。
