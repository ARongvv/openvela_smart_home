# cAGENT

cAGENT 是一个面向嵌入式平台的 C Agent 核心库。核心提供同步
`agent_run_simple()`、模型 provider 抽象、工具注册、session 管理和平台
runtime 抽象；网络、TLS、时间、日志和锁由具体平台 runtime 提供。

## 最小聊天接入

下面是最小 OpenAI-compatible 聊天接入路径，适合先验证模型和平台 runtime 是否
打通。这个例子不注册工具，也不展示 ReAct tool calling。

```c
#include <agent.h>

#include <stdio.h>
#include <stdlib.h>

#define DEMO_HOST "api.deepseek.com"
#define DEMO_API_KEY "sk-REPLACE_WITH_YOUR_KEY"
#define DEMO_MODEL "deepseek-chat"

int main(int argc, char *argv[])
{
    const char *input = argc > 1 ? argv[1] : "Hello!";
    char output[4096];
    agent_t *agent;
    int ret;

    agent = agent_create_simple("demo", "You are a helpful assistant.");
    if (!agent) {
        return EXIT_FAILURE;
    }

    ret = agent_attach_openai(agent, DEMO_HOST, DEMO_API_KEY, DEMO_MODEL);
    if (ret != AGENT_OK) {
        agent_destroy(agent);
        return EXIT_FAILURE;
    }

    ret = agent_run_simple(agent, input, output, sizeof(output));
    if (ret == AGENT_OK) {
        printf("assistant: %s\n", output);
    } else {
        printf("ERROR (%d): %s\n", ret, output[0] ? output : "no detail");
    }

    agent_destroy(agent);
    return ret == AGENT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
```

## openvela Demo

仓库里提供了一个同样风格的最小聊天 demo：

```text
packages/demos/cagent_demo
```

修改 `packages/demos/cagent_demo/src/cagent_demo_main.c` 顶部的后端配置：

```c
#define CAGENT_DEMO_HOST "api.deepseek.com"
#define CAGENT_DEMO_API_KEY "sk-REPLACE_WITH_YOUR_KEY"
#define CAGENT_DEMO_MODEL "deepseek-chat"
```

在 NSH 中运行：

```sh
ifup eth0
renew eth0
cagent_demo
cagent_demo "Hello"
```

## Runtime 选择

cAGENT 通过 Kconfig 选择默认平台 runtime。对 openvela demo，打开：

```text
CONFIG_CAGENT_DEMO=y
CONFIG_CAGENT_RUNTIME_OPENVELA=y
CONFIG_CAGENT_RUNTIME_OPENVELA_TLS=y
```

启用后，`agent_create_simple()` 会自动填充 openvela runtime callback，包括
mbedTLS HTTPS `http_post`。应用仍然可以通过 `agent_config_t.runtime` 手动注入
自己的 callback，已设置的 callback 不会被平台 runtime 覆盖。

## 下一步

最小聊天 demo 只验证模型接入。工具调用接入可以运行真实模型 demo：

```text
packages/demos/agent_tools_demo
```

它和 `cagent_demo` 一样接入 OpenAI-compatible API，并注册 `echo`、
`get_time`、`calc` 三个本地工具，用于展示：

```text
user input -> model tool_call -> local tool -> tool result -> final answer
```

工具接入从 `agent_register_tool_simple()` 开始。
