#pragma once

#include "../device/smart_home_device.h"
#include "../skills/smart_home_skill_loader.h"

#include <stddef.h>
#include <stdint.h>

#include <agent.h>

typedef struct {
    char backend_id[32];
    char host[128];
    char path[128];
    char port[8];
    char api_key[256];
    char model[64];
    int timeout_ms;
    uint32_t request_buffer_size;
    uint32_t response_buffer_size;
    uint32_t max_output_tokens;
} smart_home_model_config_t;

typedef struct {
    agent_t *agent;
    smart_home_state_t device_state;
    smart_home_skill_store_t skill_store;
    smart_home_model_config_t model_config;
    uint64_t run_start_ms;
} smart_home_agent_app_t;

int smart_home_agent_app_init(smart_home_agent_app_t *app);
void smart_home_agent_app_deinit(smart_home_agent_app_t *app);
int smart_home_agent_app_apply_model_config(
    smart_home_agent_app_t *app,
    const smart_home_model_config_t *config);
int smart_home_agent_run(smart_home_agent_app_t *app,
                         const char *input,
                         char *output,
                         size_t output_size);
