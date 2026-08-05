# smart_home 持久化配置草案

本目录只保存供审查和测试的 version 1 JSON 模板，不保存真实凭据。实现加载与保存后，
模板对应的设备端运行时路径为：

| 模板 | 运行时文件 | 内容 |
|---|---|---|
| `backends.example.json` | `/data/smart_home/backends.json` | LLM 后端预设库（可写回，新增后端不需重编译） |
| `settings.example.json` | `/data/smart_home/settings.json` | 当前选中的后端 ID（`active_backend_id`） |
| `state.example.json` | `/data/smart_home/state.json` | 本地设备和模拟环境状态 |
| `policy.example.json` | `/data/smart_home/policy.json` | 本地工具开关和远程来源默认策略 |
| `timers.example.json` | `/data/smart_home/timers.json` | 需要跨重启恢复的定时器 |
| `secrets.example.json` | `/data/smart_home/secrets.json` | 仅用于无安全存储平台的明文后备方案 |

`/data/wapi.conf` 继续由 WAPI 独立管理，不复制到这些文件中。Skill、字体和图标仍位于
`/data/res`，该目录不承载应用运行时写入。

## backends.json 语义

后端预设库与"当前选择"分离：`backends.json` 管理多份预设（新增后端 = 编辑 JSON +
刷新，不重编译），`settings.json` 只存当前选中的 `active_backend_id`。编译期保留
最小内置兜底（DeepSeek + Custom），仅用于 JSON 缺失/损坏/清空时保证系统可用。

预设字段与 `smart_home_llm_backend_preset_t` 一一对应：
`backend_id`（唯一）、`label`、`host`、`path`、`port`、`default_model`、
`default_timeout_ms`。`backend_id` 必须匹配 `^[a-z0-9_-]+$` 且长度 ≤ 32；
`backends` 数组上限为 `CONFIG_SMART_HOME_MAX_BACKENDS`（默认 8）。

API key 不写入本文件，位于 `secrets.json`（敏感隔离）。

## 通用规则

- 所有文件必须包含整数 `version`；当前只接受 `1`，不静默兼容未知版本。
- 文件大小、数组数量、字符串长度和枚举值必须有固定上限。
- 保存使用同目录临时文件、刷新并原子 `rename`，不直接覆盖现有文件。
- 配置损坏时保留原文件并回退内置非敏感默认值。
- JSON 中出现未知字段时记录告警，未知的安全相关字段应拒绝。
- `secrets.json`、API key、共享 token 和 Authorization header 不得写入日志。

## state.json 语义

当前 `state.json` 只描述 smart_home 本地模拟设备。接入 Node/MCP 后，远程设备的在线状态、
`connection_gen`、动态工具 descriptor 和实时 reported state 不写入本文件，而是在 provider
重连后重新发现。若 UI 需要展示离线缓存，必须同时保存采样时间并明确标记为 stale。

设备 `id` 必须为正数且唯一；加载后 `next_device_id` 由最大 id 加一推导，不作为独立字段
持久化。灯光亮度范围为 0 到 100；空调温度范围为 16 到 30；mode 仅接受
`cool/heat/dry/fan/auto`，fan_speed 仅接受 `low/medium/high/auto`。

## timers.json 记录格式

空模板不会创建演示定时器。实际记录采用绝对时间，避免重启后重新从完整 delay 开始：

```json
{
  "id": 1,
  "name": "sleep_reminder",
  "message": "Time to sleep",
  "created_epoch": 1785945600,
  "due_epoch": 1785945900
}
```

加载时需要定义过期策略：建议已经过期的定时器标记为 missed 并交给 UI 展示，不在启动
瞬间自动执行设备控制。

## secrets.json 限制

`secrets.example.json` 中的值必须保持为空。真实设备应优先使用芯片安全存储；只有比赛演示
或 Goldfish 环境允许把模板复制为 `secrets.json`。仓库已忽略本目录的 `secrets.json`，但
设备端 `/data` 文件和 Goldfish data 镜像仍然是明文，不能视为安全介质。
