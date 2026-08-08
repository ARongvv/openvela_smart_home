/* SPDX-License-Identifier: Apache-2.0 */

#include <cagent/types.h>
#include <smart_home_device.h>
#include <smart_home_device_service.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int g_event_count;
static smart_home_device_event_t g_last_event;

static void on_event(const smart_home_device_event_t *event, void *user_data)
{
    int *count = (int *)user_data;

    assert(event != NULL);
    (*count)++;
    g_last_event = *event;
}

static void test_state_mutation_emits_revisioned_event(void)
{
    smart_home_state_t state;
    smart_home_device_service_t service;
    char snapshot[2048];
    char events[2048];

    smart_home_device_init(&state);
    assert(smart_home_device_service_init(&service, &state) == AGENT_OK);
    smart_home_device_service_set_event_listener(&service, on_event,
                                                 &g_event_count);

    assert(smart_home_device_service_set_light(&service, "living_room", 1,
                                               73) == AGENT_OK);
    assert(smart_home_device_service_revision(&service) == 1u);
    assert(g_event_count == 1);
    assert(strcmp(g_last_event.type, "device_state_changed") == 0);
    assert(g_last_event.revision == 1u);
    assert(strstr(g_last_event.data_json, "\"brightness\":73") != NULL);

    assert(smart_home_device_service_build_snapshot_json(&service, snapshot,
                                                         sizeof(snapshot)) == AGENT_OK);
    assert(strstr(snapshot, "\"revision\":1") != NULL);
    assert(strstr(snapshot, "\"id\":\"1\"") != NULL);
    assert(strstr(snapshot, "\"brightness\":73") != NULL);

    assert(smart_home_device_service_build_events_json(&service, 0u, events,
                                                       sizeof(events)) == AGENT_OK);
    assert(strstr(events, "\"eventId\":\"evt-1\"") != NULL);
    assert(strstr(events, "\"latestRevision\":1") != NULL);
    smart_home_device_service_deinit(&service);
}

static void test_scene_is_one_logical_revision(void)
{
    smart_home_state_t state;
    smart_home_device_service_t service;

    smart_home_device_init(&state);
    assert(smart_home_device_service_init(&service, &state) == AGENT_OK);
    assert(smart_home_device_service_run_scene(&service, "movie") == AGENT_OK);
    assert(smart_home_device_service_revision(&service) == 1u);
    assert(state.devices[0].on == 1);
    assert(state.devices[0].brightness == 20);
    smart_home_device_service_deinit(&service);
}

int main(void)
{
    test_state_mutation_emits_revisioned_event();
    test_scene_is_one_logical_revision();
    printf("all device_service tests passed\n");
    return 0;
}

/* device.c 引用了 cAGENT 的 context provider 注册，测试提供 stub。 */
int agent_register_context_provider(agent_t *agent,
                                    const agent_context_provider_t *provider)
{
    (void)agent;
    (void)provider;
    return AGENT_OK;
}
