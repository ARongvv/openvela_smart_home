/**
 * smart_home LVGL agent bridge.
 */

#include "smart_home_lvgl_internal.h"

#include "../../config/smart_home_config.h"

#include <arpa/inet.h>
#include <nuttx/sched.h>
#include <sched.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "netutils/netlib.h"

#define SMART_HOME_AGENT_WORKER_STACK_SIZE 65536u

typedef struct {
    smart_home_lvgl_t *ui;
    char input[SMART_HOME_INPUT_SIZE];
} agent_job_t;

typedef struct {
    smart_home_lvgl_t *ui;
    int ret;
    char output[SMART_HOME_OUTPUT_SIZE];
} agent_done_t;

typedef struct {
    smart_home_lvgl_t *ui;
    agent_event_type_t type;
    uint32_t iteration;
    int error_code;
    char message[128];
    char tool_name[64];
    char tool_call_id[64];
} ui_event_payload_t;

#ifdef CONFIG_SMART_HOME_DEMO_DEBUG_LOG
static void agent_worker_log_context(const char *stage,
                                     const smart_home_agent_app_t *app)
{
    struct sched_param sched_param;
    struct stackinfo_s stack_info;
    smart_home_network_status_t network;
    struct in_addr address;
    char address_text[INET_ADDRSTRLEN] = "none";
    int policy = -1;
    int priority = -1;
    int stack_ret;
    int probe_ret = SMART_HOME_NETWORK_ERR_NO_IP;

    memset(&sched_param, 0, sizeof(sched_param));
    if (pthread_getschedparam(pthread_self(), &policy, &sched_param) == 0) {
        priority = sched_param.sched_priority;
    }

    memset(&stack_info, 0, sizeof(stack_info));
    stack_ret = nxsched_get_stackinfo(0, &stack_info);
    printf("[agent_worker] %s tid=%d policy=%d priority=%d "
           "stack_capacity=%zu stack_query=%d\n",
           stage,
           (int)gettid(),
           policy,
           priority,
           stack_ret == 0 ? stack_info.adj_stack_size :
                            (size_t)SMART_HOME_AGENT_WORKER_STACK_SIZE,
           stack_ret);

    if (!app) {
        printf("[agent_worker] %s network app=none\n", stage);
        return;
    }

    network = app->system_status.network_status;
    memset(&address, 0, sizeof(address));
    if (network.ifname) {
        netlib_get_ipv4addr(network.ifname, &address);
        if (address.s_addr != 0) {
            inet_ntop(AF_INET, &address, address_text, sizeof(address_text));
        }

        probe_ret = smart_home_network_probe(&network);
    }

    printf("[agent_worker] %s network if=%s ip=%s probe=%d "
           "init=%d ip_status=%d dns_status=%d online=%d\n",
           stage,
           network.ifname ? network.ifname : "none",
           address_text,
           probe_ret,
           network.init_status,
           network.ip_status,
           network.dns_status,
           network.online ? 1 : 0);
}
#endif

static void agent_done_async_cb(void *data)
{
    agent_done_t *done = (agent_done_t *)data;
    smart_home_lvgl_t *ui = done ? done->ui : NULL;

    if (!done) {
        return;
    }

    if (ui) {
        ui->request_inflight = 0;
#ifdef CONFIG_SMART_HOME_DEMO_DEBUG_LOG
        printf("[agent] reply(%d): %.200s\n",
               done->ret,
               done->output[0] ? done->output : "(empty)");
#endif
        if (done->ret == AGENT_OK) {
            smart_home_lvgl_finish_thinking(ui);
            smart_home_lvgl_append_msg_bubble(ui, done->output, 0);
            smart_home_lvgl_refresh_cards(ui);
        } else {
            char message[160];
            snprintf(message,
                     sizeof(message),
                     "Agent call failed (%d): %.96s",
                     done->ret,
                     done->output[0] ? done->output : "no detail");
            smart_home_lvgl_finish_thinking(ui);
            smart_home_lvgl_append_error_bubble(ui, message);
        }
        /* Update status hint */
        if (ui->chat_status) {
            lv_label_set_text(ui->chat_status,
                              "Done.  (NSH: smart_home \"...\")");
            lv_obj_clear_flag(ui->chat_status, LV_OBJ_FLAG_HIDDEN);
        }
        /* Force display refresh so the response appears immediately
         * without waiting for a user touch event. */
        lv_refr_now(NULL);
    }

    free(done);
}

static void *agent_worker_main(void *arg)
{
    agent_job_t *job = (agent_job_t *)arg;
    agent_done_t *done;

    if (!job) {
        return NULL;
    }

#ifdef CONFIG_SMART_HOME_DEMO_DEBUG_LOG
    agent_worker_log_context("start", job->ui ? job->ui->app : NULL);
#endif

    done = (agent_done_t *)calloc(1, sizeof(*done));
    if (!done) {
        if (job->ui) {
            job->ui->request_inflight = 0;
        }
        free(job);
        return NULL;
    }

    done->ui = job->ui;
    done->ret = smart_home_agent_run(job->ui->app,
                                     job->input,
                                     done->output,
                                     sizeof(done->output));
#ifdef CONFIG_SMART_HOME_DEMO_DEBUG_LOG
    agent_worker_log_context("done", job->ui ? job->ui->app : NULL);
#endif
    lv_async_call(agent_done_async_cb, done);
    free(job);
    return NULL;
}

int smart_home_lvgl_submit_agent_job(smart_home_lvgl_t *ui, const char *text)
{
    pthread_t tid;
    agent_job_t *job;
    int ret;

    if (!ui || !ui->app || !text || !text[0]) {
        return AGENT_ERROR_INVALID;
    }

    if (ui->request_inflight) {
        smart_home_lvgl_append_error_bubble(ui, "Previous request is still running.");
        return AGENT_ERROR_BUSY;
    }

    job = (agent_job_t *)calloc(1, sizeof(*job));
    if (!job) {
        smart_home_lvgl_append_error_bubble(ui, "Not enough memory to submit request.");
        return AGENT_ERROR_NOMEM;
    }

    job->ui = ui;
    strncpy(job->input, text, sizeof(job->input) - 1);
    ui->request_inflight = 1;

    {
        pthread_attr_t attr;

        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, SMART_HOME_AGENT_WORKER_STACK_SIZE);
        ret = pthread_create(&tid, &attr, agent_worker_main, job);
        pthread_attr_destroy(&attr);
    }
    if (ret != 0) {
        ui->request_inflight = 0;
        free(job);
        smart_home_lvgl_append_error_bubble(ui, "Failed to create Agent worker.");
        return AGENT_ERROR;
    }

    pthread_detach(tid);
    return AGENT_OK;
}

static void ui_event_async_cb(void *data)
{
    ui_event_payload_t *payload = (ui_event_payload_t *)data;
    smart_home_lvgl_t *ui;

    if (!payload) {
        return;
    }

    ui = payload->ui;
    if (!ui) {
        free(payload);
        return;
    }

    switch (payload->type) {
    case AGENT_EVENT_MODEL_REQUEST:
        smart_home_lvgl_show_thinking(ui);
        break;
    case AGENT_EVENT_TOOL_CALL:
        smart_home_lvgl_trace_tool(ui,
                                   payload->tool_name,
                                   payload->tool_call_id,
                                   -1);
        break;
    case AGENT_EVENT_TOOL_RESULT:
        if (strcmp(payload->tool_name, "set_light") == 0 ||
            strcmp(payload->tool_name, "set_ac") == 0 ||
            strcmp(payload->tool_name, "run_scene") == 0) {
            smart_home_lvgl_refresh_cards(ui);
        }
        smart_home_lvgl_trace_tool(ui,
                                   payload->tool_name,
                                   payload->tool_call_id,
                                   payload->error_code == AGENT_OK ? 1 : 0);
        break;
    case AGENT_EVENT_ERROR:
    case AGENT_EVENT_TIMEOUT:
        smart_home_lvgl_finish_thinking(ui);
        smart_home_lvgl_append_error_bubble(ui, payload->message);
        break;
    case AGENT_EVENT_RUN_DONE:
        if (payload->error_code != AGENT_OK) {
            smart_home_lvgl_finish_thinking(ui);
            smart_home_lvgl_append_error_bubble(ui, payload->message);
        }
        break;
    default:
        break;
    }

    free(payload);
}

void smart_home_lvgl_event_cb(const agent_event_t *event, void *user_data)
{
    smart_home_lvgl_t *ui = (smart_home_lvgl_t *)user_data;
    ui_event_payload_t *payload;

    if (!ui || !event) {
        return;
    }

#ifdef CONFIG_SMART_HOME_DEMO_DEBUG_LOG
    printf("[agent_event] type=%d iter=%u err=%d tool=%s msg=%s\n",
           (int)event->type,
           event->iteration,
           event->error_code,
           event->tool_name ? event->tool_name : "-",
           event->message ? event->message : "-");
#endif

    payload = (ui_event_payload_t *)calloc(1, sizeof(*payload));
    if (!payload) {
        return;
    }

    payload->ui = ui;
    payload->type = event->type;
    payload->iteration = event->iteration;
    payload->error_code = event->error_code;

    if (event->message) {
        strncpy(payload->message, event->message, sizeof(payload->message) - 1);
    }
    if (event->tool_name) {
        strncpy(payload->tool_name,
                event->tool_name,
                sizeof(payload->tool_name) - 1);
    }
    if (event->tool_call_id) {
        strncpy(payload->tool_call_id,
                event->tool_call_id,
                sizeof(payload->tool_call_id) - 1);
    }

    lv_async_call(ui_event_async_cb, payload);
}
