#include "smart_home_agent.h"
#ifdef CONFIG_SMART_HOME_APP_BRIDGE
#include "smart_home_agent_run_service.h"
#endif
#ifdef CONFIG_SMART_HOME_NODE_GATEWAY
#include "../addons/smart_home_node_gateway.h"
#endif
#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
#include "../addons/smart_home_mcp_bridge.h"
#endif

#include "../config/smart_home_backends.h"
#include "../config/smart_home_config.h"
#include "../device/smart_home_device.h"
#include "smart_home_tool_metadata.h"
#include "../smart_home_cpu_debug.h"
#include <cagent/runtime_openvela.h>
#include "../skills/smart_home_scene_catalog.h"
#include "../skills/smart_home_skills.h"
#include "../tools/smart_home_tools.h"
#include "../ui/smart_home_ui.h"

#include <stdio.h>
#include <string.h>
#include <syslog.h>

static const char g_system_prompt[] =
    "You are a smart home assistant running on an embedded device. "
    "Use tools for every device state query or device change. "
    "If a tool result reports policy_denied, say that the operation was not "
    "performed because the relevant tool is disabled in Settings, and explain "
    "how to enable it. Never claim success after a denied tool call. "
    "Reply concisely in the user's language.";

#define SMART_HOME_OPENAI_REQUEST_BUFFER_MIN  12288u
#define SMART_HOME_OPENAI_RESPONSE_BUFFER_MIN 8192u

#if defined(CONFIG_SMART_HOME_NODE_GATEWAY) || defined(CONFIG_SMART_HOME_MCP_BRIDGE) || \
    defined(CONFIG_SMART_HOME_APP_BRIDGE)
#define SMART_HOME_HAS_REMOTE_TOOLS 1
#endif

static uint32_t max_u32(uint32_t a, uint32_t b)
{
    return a > b ? a : b;
}

static int local_tool_access_index(const smart_home_agent_app_t *app,
                                   const char *tool_name)
{
    size_t index;

    if (!app || !tool_name || !tool_name[0]) {
        return -1;
    }

    for (index = 0u; index < app->local_tool_access_count; index++) {
        if (strcmp(app->local_tool_access[index].name, tool_name) == 0) {
            return (int)index;
        }
    }

    return -1;
}

static int local_tool_access_allowed(const smart_home_agent_app_t *app,
                                     const char *tool_name)
{
    int index = local_tool_access_index(app, tool_name);

    return index < 0 || app->local_tool_access[index].allowed;
}

static agent_policy_decision_t smart_home_local_tool_policy(
    const agent_policy_request_t *request, void *user_data)
{
    const smart_home_agent_app_t *app = user_data;

    if (!app || !request || request->action != AGENT_POLICY_ACTION_TOOL_CALL ||
        !request->tool_call || !request->tool_call->name) {
        return AGENT_POLICY_ALLOW;
    }

    return local_tool_access_allowed(app, request->tool_call->name)
               ? AGENT_POLICY_ALLOW
               : AGENT_POLICY_DENY;
}

static void set_empty_reply_fallback(char *output, size_t output_size)
{
    if (!output || output_size == 0u) {
        return;
    }

    snprintf(output,
             output_size,
             "抱歉，当前没有可用工具完成该操作。请检查“设置 → 工具访问”中是否已启用相应控制工具。");
}

static void smart_home_status_init(smart_home_system_status_t *status)
{
    if (!status) {
        return;
    }

    memset(status, 0, sizeof(*status));
    smart_home_network_status_init(&status->network_status);
    status->agent_status = SMART_HOME_STATUS_UNKNOWN;
    status->skills_status = SMART_HOME_STATUS_UNKNOWN;
    status->tools_status = SMART_HOME_STATUS_UNKNOWN;
    status->model_status = SMART_HOME_STATUS_UNKNOWN;
    status->node_gateway_status = SMART_HOME_STATUS_UNKNOWN;
    status->mcp_bridge_status = SMART_HOME_STATUS_UNKNOWN;
}

static void smart_home_status_error(smart_home_agent_app_t *app,
                                    const char *scope,
                                    int ret)
{
    if (!app) {
        return;
    }

    snprintf(app->system_status.last_error,
             sizeof(app->system_status.last_error),
             "%s failed: %d",
             scope ? scope : "Subsystem",
             ret);
}

#ifdef CONFIG_SMART_HOME_NODE_GATEWAY
static void smart_home_status_node_gateway_disabled(
    smart_home_agent_app_t *app, int ret)
{
    const char *reason = "initialization failed";

    if (!app) {
        return;
    }

    if (ret == AGENT_ERROR_NOTFOUND) {
        reason = "credentials file is missing";
    } else if (ret == AGENT_ERROR_PARSE) {
        reason = "credentials JSON is invalid";
    } else if (ret == AGENT_ERROR_INVALID) {
        reason = "credentials or gateway configuration is invalid";
    } else if (ret == AGENT_ERROR_NOMEM) {
        reason = "memory is unavailable";
    } else if (ret == AGENT_ERROR_NETWORK) {
        reason = "listen transport is unavailable";
    }

    snprintf(app->system_status.last_error,
             sizeof(app->system_status.last_error),
             "Node gateway disabled: %s (%d)", reason, ret);
    syslog(LOG_WARNING, "smart_home: %s\n", app->system_status.last_error);
}
#endif

#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
static void smart_home_status_mcp_bridge_disabled(smart_home_agent_app_t *app,
                                                  int ret)
{
    snprintf(app->system_status.last_error, sizeof(app->system_status.last_error),
             "MCP bridge disabled: initialization/discovery failed (%d)", ret);
    syslog(LOG_WARNING, "smart_home: %s\n", app->system_status.last_error);
}
#endif
static void smart_home_model_config_default(smart_home_model_config_t *config)
{
    if (!config) {
        return;
    }

    memset(config, 0, sizeof(*config));
    strncpy(config->backend_id, "deepseek", sizeof(config->backend_id) - 1);
    strncpy(config->host, SMART_HOME_DEMO_HOST, sizeof(config->host) - 1);
    strncpy(config->path, SMART_HOME_DEMO_PATH, sizeof(config->path) - 1);
    strncpy(config->port, SMART_HOME_DEMO_PORT, sizeof(config->port) - 1);
    strncpy(config->api_key, SMART_HOME_DEMO_API_KEY, sizeof(config->api_key) - 1);
    strncpy(config->model, SMART_HOME_DEMO_MODEL, sizeof(config->model) - 1);
    config->timeout_ms = 30000;
    config->request_buffer_size =
        max_u32(CAGENT_HTTP_REQUEST_BUFFER_SIZE,
                SMART_HOME_OPENAI_REQUEST_BUFFER_MIN);
    config->response_buffer_size =
        max_u32(CAGENT_HTTP_RESPONSE_BUFFER_SIZE,
                SMART_HOME_OPENAI_RESPONSE_BUFFER_MIN);
    config->max_output_tokens = 512u;
}

int smart_home_agent_app_init(smart_home_agent_app_t *app)
{
    agent_model_openai_config_t model_config;
    agent_model_t *model;
    const smart_home_loaded_skill_t *scene_skill;
    smart_home_scene_catalog_t scene_catalog;
    int ret;

    if (!app) {
        return AGENT_ERROR_INVALID;
    }

    memset(app, 0, sizeof(*app));
    smart_home_status_init(&app->system_status);
    smart_home_device_init(&app->device_state);
    ret = smart_home_device_service_init(&app->device_service,
                                         &app->device_state);
    if (ret != AGENT_OK) {
        app->system_status.agent_status = ret;
        smart_home_status_error(app, "Device service", ret);
        return ret;
    }
    smart_home_skill_store_init(&app->skill_store);
    smart_home_model_config_default(&app->model_config);

#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    if (pthread_mutex_init(&app->agent_mutex, NULL) != 0) {
        app->system_status.agent_status = AGENT_ERROR;
        smart_home_status_error(app, "Agent mutex", AGENT_ERROR);
        return AGENT_ERROR;
    }
    app->agent_mutex_initialized = 1;
#endif

    app->agent = agent_create_simple("smart_home_agent", g_system_prompt);
    if (!app->agent) {
        app->system_status.agent_status = AGENT_ERROR_NOMEM;
        smart_home_status_error(app, "Agent create", AGENT_ERROR_NOMEM);
        smart_home_agent_app_deinit(app);
        return AGENT_ERROR_NOMEM;
    }

    ret = smart_home_device_register_context(app->agent, &app->device_state);
    if (ret != AGENT_OK) {
        app->system_status.agent_status = ret;
        smart_home_status_error(app, "Device context", ret);
        smart_home_agent_app_deinit(app);
        return ret;
    }

    ret = smart_home_skills_register(app->agent, &app->skill_store);
    app->system_status.skills_status = ret;
    app->system_status.skills_loaded = app->skill_store.count;
    if (ret != AGENT_OK) {
        smart_home_status_error(app, "Skills", ret);
        smart_home_agent_app_deinit(app);
        return ret;
    }

    scene_skill = smart_home_skill_store_find(&app->skill_store,
                                              "smart_home_scenes");
    ret = smart_home_scene_catalog_load(
        scene_skill ? scene_skill->context_text : NULL, &scene_catalog);
    if (ret != AGENT_OK) {
        app->system_status.skills_status = ret;
        smart_home_status_error(app, "Scene catalog", ret);
        smart_home_agent_app_deinit(app);
        return ret;
    }
    ret = smart_home_device_service_set_scene_catalog(&app->device_service,
                                                       &scene_catalog);
    if (ret != AGENT_OK) {
        app->system_status.tools_status = ret;
        smart_home_status_error(app, "Scene service", ret);
        smart_home_agent_app_deinit(app);
        return ret;
    }

    ret = smart_home_tools_register(app->agent, &app->device_service);
    app->system_status.tools_status = ret;
    if (ret != AGENT_OK) {
        smart_home_status_error(app, "Tools", ret);
    }

    ret = agent_set_policy_callback(app->agent,
                                    smart_home_local_tool_policy,
                                    app);
    if (ret != AGENT_OK) {
        app->system_status.tools_status = ret;
        smart_home_status_error(app, "Tool policy", ret);
        smart_home_agent_app_deinit(app);
        return ret;
    }

    agent_set_event_callback(app->agent,
                             smart_home_ui_event_cb,
                             &app->run_start_ms);

    model_config = agent_model_openai_config_default();
    model_config.host = app->model_config.host;
    model_config.path = app->model_config.path;
    model_config.port = app->model_config.port;
    model_config.api_key = app->model_config.api_key;
    model_config.model = app->model_config.model;
    model_config.timeout_ms = (uint32_t)app->model_config.timeout_ms;
    model_config.request_buffer_size = app->model_config.request_buffer_size;
    model_config.response_buffer_size = app->model_config.response_buffer_size;

    model = agent_model_openai_create(&model_config);
    if (!model) {
        app->system_status.model_status = AGENT_ERROR_NOMEM;
        smart_home_status_error(app, "Model create", AGENT_ERROR_NOMEM);
        smart_home_agent_app_deinit(app);
        return AGENT_ERROR_NOMEM;
    }

    ret = agent_set_model_owned(app->agent, model);
    if (ret != AGENT_OK) {
        app->system_status.model_status = ret;
        smart_home_status_error(app, "Model bind", ret);
        agent_model_destroy(model);
        smart_home_agent_app_deinit(app);
        return ret;
    }

    ret = smart_home_agent_app_apply_model_config(app, &app->model_config);
    if (ret != AGENT_OK) {
        smart_home_status_error(app, "Model config", ret);
        smart_home_agent_app_deinit(app);
        return ret;
    }

#ifdef CONFIG_SMART_HOME_APP_BRIDGE_CHAT
    ret = smart_home_agent_run_service_start(&app->run_service, app);
    if (ret != AGENT_OK) {
        smart_home_status_error(app, "Agent run service", ret);
        smart_home_agent_app_deinit(app);
        return ret;
    }
#endif

#ifdef CONFIG_SMART_HOME_NODE_GATEWAY
    ret = smart_home_node_gateway_start(&app->node_gateway, app->agent,
                                        &app->agent_mutex);
    app->system_status.node_gateway_status = ret;
    if (ret != AGENT_OK) {
#ifdef CONFIG_SMART_HOME_NODE_GATEWAY_REQUIRED
        smart_home_status_error(app, "Node gateway", ret);
        smart_home_agent_app_deinit(app);
        return ret;
#else
        smart_home_status_node_gateway_disabled(app, ret);
#endif
    }
#endif

#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
    ret = smart_home_mcp_bridge_start(&app->mcp_bridge, app->agent,
                                      &app->agent_mutex);
    app->system_status.mcp_bridge_status = ret;
    if (ret != AGENT_OK) {
        /* 手动发现模式下，配置错误只禁用 MCP，不影响本地和 Node 功能。 */
        smart_home_status_mcp_bridge_disabled(app, ret);
    }
#endif

    app->system_status.agent_status = AGENT_OK;
    return AGENT_OK;
}

void smart_home_agent_app_deinit(smart_home_agent_app_t *app)
{
    if (!app) {
        return;
    }

#ifdef CONFIG_SMART_HOME_MCP_BRIDGE
    smart_home_mcp_bridge_stop(&app->mcp_bridge);
#endif
#ifdef CONFIG_SMART_HOME_NODE_GATEWAY
    smart_home_node_gateway_stop(&app->node_gateway);
#endif
#ifdef CONFIG_SMART_HOME_APP_BRIDGE_CHAT
    smart_home_agent_run_service_stop(&app->run_service);
#endif
    if (app->agent) {
        agent_destroy(app->agent);
    }
    smart_home_skill_store_deinit(&app->skill_store);
    smart_home_device_service_deinit(&app->device_service);
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    if (app->agent_mutex_initialized) {
        pthread_mutex_destroy(&app->agent_mutex);
    }
#endif
    memset(app, 0, sizeof(*app));
}

void smart_home_agent_app_set_network_status(
    smart_home_agent_app_t *app,
    const smart_home_network_status_t *status)
{
    if (!app) {
        return;
    }

    if (status) {
        app->system_status.network_status = *status;
    } else {
        smart_home_network_status_init(&app->system_status.network_status);
    }

    if (!app->system_status.network_status.online) {
        int ret = app->system_status.network_status.dns_status;

        if (ret >= 0) {
            ret = app->system_status.network_status.ip_status;
        }
        if (ret >= 0) {
            ret = app->system_status.network_status.init_status;
        }
        smart_home_status_error(app, "Network", ret);
    }
}

int smart_home_agent_app_apply_model_config(
    smart_home_agent_app_t *app,
    const smart_home_model_config_t *config)
{
    agent_model_t *model;
    agent_limits_t limits = AGENT_LIMITS_DEFAULT;
    char error[96];
    int ret;

    if (!app || !app->agent || !config) {
        if (app) {
            app->system_status.model_status = AGENT_ERROR_INVALID;
            smart_home_status_error(app, "Model config", AGENT_ERROR_INVALID);
        }
        return AGENT_ERROR_INVALID;
    }

    ret = smart_home_model_config_validate(config, error, sizeof(error));
    if (ret != AGENT_OK) {
        app->system_status.model_status = ret;
        strncpy(app->system_status.last_error,
                error,
                sizeof(app->system_status.last_error) - 1u);
        app->system_status.last_error[
            sizeof(app->system_status.last_error) - 1u] = '\0';
        return ret;
    }

    model = agent_get_model(app->agent);
    if (!model) {
        app->system_status.model_status = AGENT_ERROR_MODEL;
        smart_home_status_error(app, "Model", AGENT_ERROR_MODEL);
        return AGENT_ERROR_MODEL;
    }

#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_lock(&app->agent_mutex);
#endif
    ret = agent_model_openai_set_backend(model,
                                         config->host,
                                         config->path,
                                         config->port);
    if (ret != AGENT_OK) {
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
        pthread_mutex_unlock(&app->agent_mutex);
#endif
        app->system_status.model_status = ret;
        smart_home_status_error(app, "Model backend", ret);
        return ret;
    }

    ret = agent_model_openai_set_api_key(model, config->api_key);
    if (ret != AGENT_OK) {
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
        pthread_mutex_unlock(&app->agent_mutex);
#endif
        app->system_status.model_status = ret;
        smart_home_status_error(app, "Model API key", ret);
        return ret;
    }

    ret = agent_model_openai_set_model(model, config->model);
    if (ret != AGENT_OK) {
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
        pthread_mutex_unlock(&app->agent_mutex);
#endif
        app->system_status.model_status = ret;
        smart_home_status_error(app, "Model name", ret);
        return ret;
    }

    limits.timeout_ms = (uint32_t)config->timeout_ms;
    limits.per_model_timeout_ms = (uint32_t)config->timeout_ms;
    limits.max_output_tokens = config->max_output_tokens > 0u
                                   ? config->max_output_tokens
                                   : limits.max_output_tokens;
    ret = agent_set_limits(app->agent, &limits);
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_unlock(&app->agent_mutex);
#endif
    if (ret != AGENT_OK) {
        app->system_status.model_status = ret;
        smart_home_status_error(app, "Agent limits", ret);
        return ret;
    }

    app->model_config = *config;
    app->system_status.model_status = AGENT_OK;
    return AGENT_OK;
}

int smart_home_agent_run(smart_home_agent_app_t *app,
                         const char *input,
                         char *output,
                         size_t output_size)
{
    char stack_marker;
    agent_request_t request;
    agent_response_t response;
    int ret;

    if (!app || !app->agent || !input || !output || output_size == 0u) {
        return AGENT_ERROR_INVALID;
    }

    memset(&request, 0, sizeof(request));
    memset(&response, 0, sizeof(response));
    output[0] = '\0';

    request.session_id = SMART_HOME_SESSION_ID;
    request.input = input;
    response.output = output;
    response.output_size = output_size;
    smart_home_cpu_debug_log("agent-run-start");
    ov_mem_region_log("agent-run-stack", &stack_marker);

#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_lock(&app->agent_mutex);
#endif
    ret = agent_run(app->agent, &request, &response);
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_unlock(&app->agent_mutex);
#endif
    if (ret == AGENT_OK && output[0] == '\0') {
        set_empty_reply_fallback(output, output_size);
    }
    return ret;
}

int smart_home_agent_app_enumerate_tools(
    const smart_home_agent_app_t *app,
    agent_tool_enumerate_fn callback,
    void *user_data)
{
    int ret;

    if (!app || !app->agent || !callback) {
        return AGENT_ERROR_INVALID;
    }

#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_lock((pthread_mutex_t *)&app->agent_mutex);
#endif
    ret = agent_tool_enumerate(app->agent, callback, user_data);
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_unlock((pthread_mutex_t *)&app->agent_mutex);
#endif
    return ret;
}

typedef struct {
    const char *name;
    int is_local;
    int core_enabled;
} local_tool_match_t;

static int match_local_tool(const agent_tool_info_t *tool, void *user_data)
{
    local_tool_match_t *match = user_data;

    if (tool && match && tool->name && match->name &&
        strcmp(tool->name, match->name) == 0 &&
        tool->group_id == SMART_HOME_TOOL_GROUP_LOCAL) {
        match->is_local = 1;
        match->core_enabled = tool->enabled;
    }

    return AGENT_OK;
}

int smart_home_agent_app_set_local_tool_access(smart_home_agent_app_t *app,
                                               const char *tool_name,
                                               int allowed)
{
    local_tool_match_t match = {
        .name = tool_name,
        .is_local = 0,
    };
    int ret;

    if (!app || !app->agent || !tool_name || !tool_name[0]) {
        if (app) {
            app->system_status.tools_status = AGENT_ERROR_INVALID;
            smart_home_status_error(app, "Tool access", AGENT_ERROR_INVALID);
        }
        return AGENT_ERROR_INVALID;
    }

#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_lock(&app->agent_mutex);
#endif
    ret = agent_tool_enumerate(app->agent, match_local_tool, &match);
    if (ret == AGENT_OK && !match.is_local) {
        ret = AGENT_ERROR_NOTSUP;
    }
    if (ret == AGENT_OK && !match.core_enabled) {
        ret = AGENT_ERROR_NOTSUP;
    }
    if (ret == AGENT_OK) {
        int index = local_tool_access_index(app, tool_name);

        if (index < 0) {
            size_t name_length = strlen(tool_name);

            if (name_length >= SMART_HOME_LOCAL_TOOL_NAME_SIZE) {
                ret = AGENT_ERROR_LIMIT;
            } else if (app->local_tool_access_count >=
                       SMART_HOME_LOCAL_TOOL_ACCESS_MAX) {
                ret = AGENT_ERROR_LIMIT;
            } else {
                index = (int)app->local_tool_access_count++;
                memcpy(app->local_tool_access[index].name,
                       tool_name,
                       name_length + 1u);
            }
        }

        if (ret == AGENT_OK && index >= 0) {
            app->local_tool_access[index].allowed = allowed ? 1 : 0;
        }
    }
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_unlock(&app->agent_mutex);
#endif

    app->system_status.tools_status = ret;
    if (ret != AGENT_OK) {
        smart_home_status_error(app, "Tool access", ret);
        return ret;
    }

    app->system_status.last_error[0] = '\0';
    return AGENT_OK;
}

int smart_home_agent_app_local_tool_access_allowed(
    const smart_home_agent_app_t *app, const char *tool_name, int *allowed)
{
    if (!app || !tool_name || !tool_name[0] || !allowed) {
        return AGENT_ERROR_INVALID;
    }

#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_lock((pthread_mutex_t *)&app->agent_mutex);
#endif
    *allowed = local_tool_access_allowed(app, tool_name) ? 1 : 0;
#ifdef SMART_HOME_HAS_REMOTE_TOOLS
    pthread_mutex_unlock((pthread_mutex_t *)&app->agent_mutex);
#endif
    return AGENT_OK;
}
