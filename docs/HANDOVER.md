# openvela_smarthome 交接文档

> 交接时间：2026-08-04（最后更新：2026-08-05）
> 交接人：Tang LinJie（dev 分支）
> 项目：openvela 智能体大赛参赛作品 — SmartHome AI Agent（基于自研 cAGENT）
> 交接目的：让接手人（人或 AI）快速接上"任务 B（多设备协作）与任务 C（MCP 协议扩展）"开发，
> 无需重新从零调研。
>
> **2026-08-05 更新：**任务 B/C 的当前设计已冻结为
> `docs/design/cagent-addons-design-rev2.md`。本次更新替换了原交接稿中的 MQTT-first、3 个聚合
> 工具和 provider 未决结论；v1 只保留为历史背景。

---

## 一、一句话项目定位

SmartHome AI Agent 运行在 openvela（NuttX RTOS）上，用自研 cAGENT 框架做 ReAct 推理，
自然语言控制灯光/空调等（虚拟）家居设备。当前任务 B 的 addons 协议库与
gateway/glue 核心已完成，正向 smart_home 应用接入收口；任务 C 的标准 MCP 直连 client
尚待实施。

---

## 二、仓库结构与关键路径

```
openvela_smarthome/
├── README.md                     # 作品总说明（初赛/复赛完成度表）
├── demos/smart_home/             # ★ 主应用：8 个业务工具 + read_skill + 5 Skill + 双 UI
│   ├── src/agent/                # cAGENT 装配、工具访问控制 API
│   ├── src/tools/                # 8 个业务工具（直接持有 smart_home_state_t）
│   ├── src/device/               # 虚拟设备表 + 场景
│   ├── src/ui/lvgl/              # 三页面 UI（含 Settings 工具开关）
│   └── docs/                     # dev.md（历史排障）、dual-platform-guide.md 等
├── packages/cAGENT/              # ★ 自研 Agent core（推理内核，任务 B/C 尽量零改动）
│   ├── include/cagent/*.h        # 公共 API（tools.h 是任务 B/C 的主要接触面）
│   ├── src/core/                 # agent_loop.c（ReAct）、agent_internal.h（内部结构）
│   ├── src/tools/                # tool_registry.c / tool_schema.c / tool_guard.c
│   └── docs/capability-gap.md    # 能力盘点与缺口分析（B/C 开发依据）
├── packages/cagent_addons/       # ★ 任务 B/C 扩展包（P0/P1 库完成，P2 核心完成）
│   ├── include/cagent_addons/    # transport / WS / Node / remote_tool / MCP 公共契约
│   ├── src/transport/            # WS transport：client/server、peer、读线程、写互斥
│   ├── src/node/                 # WS frame、OpenClaw proto、client、gateway（已实现）
│   ├── src/glue/remote_tool.c    # 动态 catalog/mutation/inflight（已实现）
│   ├── src/mcp/mcp_bridge.c      # 标准 MCP Streamable HTTP client 骨架（P3 待实现）
│   └── tests/                    # 6 个 host 测试 + golden frame fixtures
├── board/                        # goldfish / esp32s3-box-3 的 defconfig
├── docs/
│   ├── cagent-addons-design.md       # 任务 B/C v1 历史设计（页首已标记 superseded）
│   ├── cagent-addons-design-rev2.md  # ★ 当前事实：WS + 全量远程工具注册 + 标准 MCP 直连
│   ├── cagent-tool-introspection-group-id-design.md # 工具三维属性 + 只读自省 API（待实现）
│   ├── mobile-companion-app-design.md # 手机 Companion App 方案（独立于任务 B/C 主链）
│   ├── multi-device-collaboration-plan.md   # 多设备协作规划（已提交）
│   ├── mcp-extension-plan.md             # MCP 扩展规划（已与 rev2 对齐）
│   └── tool-access-control-plan.md       # 工具开关方案（已实现）
└── scripts/                      # ESP32 mbedTLS 补丁 ×3、LittleFS 镜像、字体子集
```

---

## 三、当前状态（截至交接）

### 3.1 已完成（本交接提交完成后，dev 领先 `origin/dev` 8 个提交）

| 提交 | 内容 |
|------|------|
| `bc31ede` feat(cagent, docs, smart_home) | 增加工具启用状态查询 API，并接入访问控制方案 |
| `50c8ebd` feat(smart_home) | 工具访问控制：9 工具开关 UI + 应用层 API（Settings 页 Tool Access 卡片） |
| `5906039` feat(cagent_addons) | addons 包骨架（14 文件）+ v1 设计文档 |
| `1741abb` docs | 任务 B/C 规划文档 + cAGENT 能力盘点 |
| `306fc51` feat(cagent-addons) | 冻结 transport/Node 契约，实现 WS frame、Node proto 和 golden frame 测试 |
| `01de382` feat(cagent-addons) | 实现 Node gateway 与 remote-tool catalog/glue 生命周期 |
| `16b8b35` feat(cagent-addons) | 实现真实 WS transport、Node client 与端到端 host 测试 |
| 本交接提交 | 核对任务 A/D/E/F 五份方案、addons 进度和 policy API 边界 |

### 3.2 本次核对并纳入版本管理的文档

| 文件 | 核对重点 |
|------|----------|
| `docs/HANDOVER.md` | 交接事实、实施进度与下一步 |
| `docs/plans/llm-backend-toolcall-comparison.md` | 任务 D：多 LLM 工具调用对比方案 |
| `docs/plans/security-policy-plan.md` | 任务 E：policy 细粒度策略方案 |
| `docs/plans/mobile-companion-app-design.md` | 任务 F：手机 Companion App 方案 |
| `demos/smart_home/docs/skill-hot-reload.md` | 任务 A：Skill 热加载方案 |

### 3.3 工作区注意项

- `demos/smart_home/src/config/smart_home_config.h` 中 `SMART_HOME_DEMO_API_KEY`
  是**真实新 key**（用户明确决定提交进历史，接手人勿改回占位符，但知悉风险）。
- goldfish defconfig 已恢复 `# CONFIG_FEATURE_FRAMEWORK / # CONFIG_QUICKAPP` 注释（防编译错）。

---

## 四、任务 B/C 方案要点（接手必读）

### 4.1 关键设计决策（v2 修订，见 rev2 文档）

1. **Node 主传输：WS/OpenClaw；MQTT/BLE 只预留 transport 接口**
   - P1 实现 WebSocket over TCP 和 protocol 3，默认 `ws://<host>:18790/`；
   - gateway 为一个 accept 线程 + 每 peer 一个 reader，发送路径 per-peer 加锁；
   - MQTT/BLE 不进入 P1-P3，待 WS 主链验收后再评估。
2. **LLM 工具面：全量动态注册远程工具**
   - Node 注册为 `node_<id>_<command>`，MCP 注册为 `mcp_<server>_<tool>`；
   - 本地 9 个细粒度工具保持不变，不改成聚合工具；
   - 预算为 9 local + 最多 8 Node + 最多 4 MCP = 21，smart_home 显式配置
     `CONFIG_CAGENT_MAX_TOOLS=24`，并验证真实 schema/request buffer。
3. **MCP：设备直连标准 MCP Streamable HTTP tools-only Profile**
   - 默认 QEMU endpoint 为 `http://10.0.2.2:<port>/mcp`；真机使用受控 HTTPS endpoint；
   - 设备执行 `initialize`、`notifications/initialized`、`tools/list`、`tools/call`；不支持
     stdio、SSE 流、OAuth 或 server→client request；复杂 server 后续才使用 sidecar。
4. **provider：本期延后**
   - P1-P3 使用现有 `agent_register_tool()`/`agent_unregister_tool()`；
   - provider 只在远端工具达到几十个、插件频繁加载或多 Agent 发现时重新评审；
   - MCP server/exporter 与 tool provider 是两个方向，不能混为一谈。
5. **工具元数据：三个正交维度 + core 只读自省（字段与本地注册已实现）**
   - `group_id`：应用定义的生命周期/来源分组，smart_home 使用 Local/Node/MCP=0/10/20；
   - `category_id`：应用定义的展示分类，smart_home 使用 Uncategorized/Query/Control/Skill；
   - `flags`：cAGENT core 通用可见性和风险属性，policy 不从 category 推导权限；
   - core 已存储 category；只读 list/get 与 policy 透传待实现。core 不解释应用数字；实施
     步骤见 `docs/design/cagent-tool-introspection-group-id-design.md`。

### 4.2 参考实现（openvela 官方 ai_agent）

| 参考 | 位置 | 要点 |
|------|------|------|
| node 客户端 | `packages/ai_agent/src/node/node_client.c` | WS 客户端 + OpenClaw 帧 |
| hub 节点管理 | `packages/ai_agent/src/node/node_manager.c` | provider 模式、pending 表、掉线唤醒 |
| MCP client | `packages/ai_agent/src/tools/mcp_client.c` | Streamable HTTP、initialize/tools/list/call |
| 高德工具 | `packages/ai_agent/src/tools/tool_amap.c` | weather/geocode/search（REST，可作自建 MCP server 参考） |

**已核实的协议细节**（实现 addons 时直接引用）：
- OpenClaw 帧：`evt/req/res` 三类型；`connect`（含 commands）、`node.invoke.request`、
  `node.invoke.result`；`paramsJSON`/`payloadJSON` 是**字符串化 JSON**。
- 工具命名：官方 `node.<id>.<cmd>` 含点号，OpenAI 后端可能拒绝 → addons 用**下划线**
  `node_<id>_<cmd>`（线上协议帧不变，仅 LLM 可见名不同）。
- 参数归一化：LLM 可能把数字发成字符串，官方有字符串→数字转换，addons 要带上。
- 写锁：并发 invoke 会交错破坏 WS 帧流，发送路径必须加锁（官方踩过坑）。
- cAGENT 执行链：`agent_tool_execute()` 在 [tool_guard.c:139](packages/cAGENT/src/tools/tool_guard.c#L139)，
  对当前全量动态注册工具执行单表精确查找并经过 policy/guard；provider 仅为未来候选，
  不进入 P1-P3。

---

## 五、未决事项与下一步（接手人重点）

### 5.1 尽快处理

1. 完成 `demos/sensor_node` 和独立 Python mock gateway，用官方语义验证现有
   WS/OpenClaw 客户端、gateway 与 golden frames，避免两个自建端“错误兼容”。
2. 把 gateway/catalog mutation 接入 smart_home 的单 worker，动态工具状态接入
   Tool Access UI，并在 board defconfig 中验证 `CONFIG_CAGENT_MAX_TOOLS=24`。
3. P2 应用闭环通过后实施标准 MCP 直连 client，保存脱敏 JSON-RPC trace。

### 5.2 任务 B/C 实施（按 rev2 分期）

| 阶段 | 内容 | 依赖 |
|------|------|------|
| **P0** contract 冻结 | transport ownership、默认端点、容量、命名、错误码、MCP Client Profile、golden frames | **已完成** |
| **P1** WS/Node 协议层 + node demo | `ws_transport`、WS frame、`node_proto`、Node client 已完成；`sensor_node` 与独立 mock 待补 | P0；**库完成，demo 待补** |
| **P2** gateway + 动态 glue（任务 B） | 多 peer、pending、catalog/mutation/inflight 已完成；smart_home/UI/board 接入待补 | P1；**核心完成** |
| **P3** MCP client（任务 C） | 标准 Streamable HTTP Profile、`mcp_*` 发现/注册/调用、故障降级 | P2 glue 稳定后 |
| **P4** 真机与扩展 | BOX-3、容量/故障验收；真实 ai_agent 双向互通为 best-effort 加分项 | P3 |

### 5.3 已冻结的实现细节

1. transport 使用逻辑 peer/event；payload 只在 callback 内有效，callback 禁止阻塞，
   `stop()` 负责关闭 I/O 并 join 全部内部线程。
2. `public_name` 的 64 字符上限包含前缀；完整拼接后超长或清洗碰撞均拒绝，不截断。
3. allowlist/priority 来自 `/data/cagent_addons.json`；超配额时按 priority 降序、
   `route_id` 字典序稳定选取，不依赖连接顺序。
4. addon 使用 monotonic deadline 真正中断 Node pending/MCP I/O；cAGENT 的 tool timeout
   仅作 callback 返回后的第二道检查。
5. glue 生命周期在 host 上链接真实 cAGENT 静态库并使用 mock model 测试，不等待 NuttX。

### 5.4 已完成的 host 验证

- `packages/cagent_addons/tests/` 现有 6 个测试：WS frame、WS loopback、Node proto、
  remote-tool lifecycle、gateway 和真实 transport 端到端。
- 严格编译与 ASAN/UBSAN 配置均通过 6/6；已做 `__NuttX__` 条件编译检查。
- 尚未完成整个 openvela 固件的 NuttX 链接/运行验收，不应把 host 通过表述为
  板级集成完成。

### 5.5 其他已知限制（不做，但记录）

- cAGENT 无异步/步进 loop、无长期记忆、无工具并行（capability-gap.md 已裁决 defer）；
- MQTT/BLE transport、WSS 和 tool provider 均为 P4 之后的独立演进项；
- 任务 C 首期可使用现有或自建的标准 MCP server 包装高德 REST；设备必须保存真实
  `initialize/tools/list/tools/call` trace，不能只用普通 REST 冒充 MCP。

---

## 六、环境与构建速查

```bash
# 应用/包软链接（已就位，接手时确认）
readlink -f packages/demos/smart_home          # → openvela_smarthome/demos/smart_home
readlink -f packages/cAGENT                     # → openvela_smarthome/packages/cAGENT
readlink -f packages/cagent_addons              # → openvela_smarthome/packages/cagent_addons

# 自定义 board config 仅在作为 vendor board 的 defconfig 链接后才能构建
mkdir -p vendor/openvela/boards/vela/configs/goldfish-smart_home
ln -sfn "$(pwd)/openvela_smarthome/board/goldfish-arm64/configs/smart_home/defconfig" \
  vendor/openvela/boards/vela/configs/goldfish-smart_home/defconfig
mkdir -p vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home
ln -sfn "$(pwd)/openvela_smarthome/board/esp32s3-box-3/configs/smart_home/defconfig" \
  vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home/defconfig

# 编译 goldfish（QEMU 主开发）
source build/envsetup.sh
./build.sh vendor/openvela/boards/vela/configs/goldfish-smart_home/ -j$(nproc)

# 启动 + 部署资源
mkdir -p cmake_out/vela_goldfish-arm64-v8a-ap
cp nuttx/.config cmake_out/vela_goldfish-arm64-v8a-ap/ && cp nuttx/vela_*.bin cmake_out/vela_goldfish-arm64-v8a-ap/
ln -sf ../../nuttx/nuttx cmake_out/vela_goldfish-arm64-v8a-ap/nuttx
./emulator.sh cmake_out/vela_goldfish-arm64-v8a-ap
# NSH: ifup eth0 → renew eth0 → adb push packages/demos/smart_home/res /data/
#     smart_home "打开客厅灯，亮度35%"（带参走 console，验证闭环最快）

# 真机 BOX-3（需先并行跑 3 个 mbedTLS 补丁脚本，见 scripts/readme.md）
./build.sh vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/smart_home/ -j$(nproc)
```

---

## 七、给接手人的 3 条建议

1. **先读 rev2 文档**（当前设计事实来源），再读 capability-gap.md（内核缺口），
   最后看 v1 设计作为演进背景。
2. **任务 B/C 的 P1-P3 不需要动 cAGENT 内核**——若发现必须动内核，先回到
   rev2 §五（provider）、§十（决策记录）和 §十二（实施清单），核对是否绕开了
   glue catalog、mutation queue 或 addon 自执行 deadline。
3. **协议层是纯 C，glue 测试使用真实 cAGENT**——WS/node_proto 应在主机独立构建并用
   golden frames + Python mock gateway 验收；catalog/mutation/inflight 则链接 cAGENT
   standalone 静态库和 mock model。这两类测试共同验证分层是否真实成立。
