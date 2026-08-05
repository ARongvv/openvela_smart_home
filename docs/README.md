# docs 文档索引

本目录按**用途**组织 smart_home 项目的文档。维护原则：

- `contest/`：比赛赛题与交付物（对外材料）。
- `plans/`：任务 A-F 的**方案**（评委看"复赛增量"的依据）。
- `design/`：**实现设计**（与具体任务绑定的技术方案，含 addons / 持久化）。
- 根目录：`HANDOVER.md`（交接文档，单一文件不建目录）。

> 注意：`demos/smart_home/docs/` 是**应用级文档**（构建/排障/UI/环境模拟等），
> `packages/cAGENT/docs/` 是**cAGENT 内核文档**（架构/API/缺口分析），
> 职责不同，不并入本目录。

## contest/ — 比赛赛题与交付物

| 文件 | 内容 |
|------|------|
| [contest_problem.md](contest/contest_problem.md) | 赛题说明（初赛/复赛要求、评分标准） |
| [deliverable_preliminary.md](contest/deliverable_preliminary.md) | 初赛交付物详细文档 |

## plans/ — 任务 A-F 方案

| 文件 | 任务 | 内容 |
|------|------|------|
| [multi-device-collaboration-plan.md](plans/multi-device-collaboration-plan.md) | B | 多设备协作方案（中心协调、device_service、Saga） |
| [mcp-extension-plan.md](plans/mcp-extension-plan.md) | C | MCP 协议扩展方案（网关/sidecar、RPC v1） |
| [llm-backend-toolcall-comparison.md](plans/llm-backend-toolcall-comparison.md) | D | 多 LLM 工具调用对比方案 |
| [security-policy-plan.md](plans/security-policy-plan.md) | E | policy 细粒度策略方案 |
| [tool-access-control-plan.md](plans/tool-access-control-plan.md) | E | 工具启停/开关方案（已实现） |
| [mobile-companion-app-design.md](plans/mobile-companion-app-design.md) | F | 手机 Companion App 方案 |

> 任务 A（Skill 热加载）：见 [demos/smart_home/docs/skill-hot-reload.md](../demos/smart_home/docs/skill-hot-reload.md)。

## design/ — 实现设计

| 文件 | 内容 |
|------|------|
| [cagent-addons-design.md](design/cagent-addons-design.md) | addons 方案 v1（已标记 superseded） |
| [cagent-addons-design-rev2.md](design/cagent-addons-design-rev2.md) | **当前事实**：WS/OpenClaw + 全量远程工具注册 + MCP sidecar |
| [cagent-tool-introspection-group-id-design.md](design/cagent-tool-introspection-group-id-design.md) | 工具内省与 group_id 语义设计 |
| [config-store-plan.md](design/config-store-plan.md) | 统一 JSON 配置存取模块方案 |
| [session-persistence-plan.md](design/session-persistence-plan.md) | cAGENT 会话持久化（export/import）方案 |

## 根目录

| 文件 | 内容 |
|------|------|
| [HANDOVER.md](HANDOVER.md) | 交接文档（当前状态、未决事项、下一步） |
