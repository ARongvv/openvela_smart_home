/* SPDX-License-Identifier: Apache-2.0 */
/** Standalone DNS/TCP/TLS probe for ESP32-S3-BOX-3. */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif

#include "runtime_openvela.h"

#include <agent.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <nuttx/sched.h>
#include <pthread.h>
#include <sched.h>
#include <sys/socket.h>

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>

#ifndef CONFIG_TLS_PROBE_TIMEOUT_MS
#define CONFIG_TLS_PROBE_TIMEOUT_MS 30000
#endif

#ifndef CONFIG_TLS_PROBE_REPEAT
#define CONFIG_TLS_PROBE_REPEAT 1
#endif

/* Matches the LVGL smart_home agent worker stack request. */
#define TLS_PROBE_AGENT_WORKER_STACK_SIZE 65536u

typedef struct {
    const char *host;
    const char *port;
    uint32_t timeout_ms;
    unsigned int attempt;
    int rc;
} threaded_probe_t;

static void probe_log(const char *format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    vfprintf(stdout, format, arguments);
    va_end(arguments);
    fputc('\n', stdout);
    fflush(stdout);
}

static void probe_log_thread_context(const char *stage)
{
    struct sched_param sched_param;
    struct stackinfo_s stack_info;
    int policy = -1;
    int priority = -1;
    int stack_ret;

    memset(&sched_param, 0, sizeof(sched_param));
    if (pthread_getschedparam(pthread_self(), &policy, &sched_param) == 0) {
        priority = sched_param.sched_priority;
    }

    memset(&stack_info, 0, sizeof(stack_info));
    stack_ret = nxsched_get_stackinfo(0, &stack_info);
    probe_log("thread %s tid=%d policy=%d priority=%d "
              "stack_capacity=%zu stack_query=%d",
              stage,
              (int)gettid(),
              policy,
              priority,
              stack_ret == 0 ? stack_info.adj_stack_size :
                               (size_t)TLS_PROBE_AGENT_WORKER_STACK_SIZE,
              stack_ret);
}

static int print_ipv4_addresses(const char *host, const char *port)
{
    struct addrinfo hints;
    struct addrinfo *results = NULL;
    struct addrinfo *item;
    char address[INET_ADDRSTRLEN];
    int count = 0;
    int rc;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    probe_log("DNS resolving host=%s port=%s", host, port);
    rc = getaddrinfo(host, port, &hints, &results);
    if (rc != 0 || !results) {
        probe_log("DNS failed host=%s rc=%d errno=%d", host, rc, errno);
        return -1;
    }

    for (item = results; item; item = item->ai_next) {
        const struct sockaddr_in *peer;

        if (item->ai_family != AF_INET || !item->ai_addr) {
            continue;
        }

        peer = (const struct sockaddr_in *)item->ai_addr;
        if (!inet_ntop(AF_INET, &peer->sin_addr, address, sizeof(address))) {
            continue;
        }

        probe_log("DNS resolved ipv4=%s", address);
        count++;
    }

    freeaddrinfo(results);
    return count > 0 ? 0 : -1;
}

static int run_probe(const char *host, const char *port, uint32_t timeout_ms,
                     unsigned int attempt)
{
    ov_tls_ctx_t *tls;
    int rc;
    int fd;

    probe_log("--- attempt %u ---", attempt);
    if (print_ipv4_addresses(host, port) != 0) {
        return AGENT_ERROR_NETWORK;
    }

    probe_log("TCP/TLS connecting host=%s port=%s timeout_ms=%u SNI=%s",
              host, port, timeout_ms, host);
    tls = ov_tls_create();
    if (!tls) {
        probe_log("TLS context create failed");
        return AGENT_ERROR_NOMEM;
    }

    rc = ov_tls_connect(tls, host, port, timeout_ms);
    fd = ov_tls_get_fd(tls);
    if (rc == AGENT_OK) {
        probe_log("TLS handshake OK fd=%d host=%s", fd, host);
    } else {
        probe_log("TLS handshake FAILED rc=%d fd=%d host=%s", rc, fd, host);
    }

    ov_tls_ctx_free(tls);
    return rc;
}

static void *threaded_probe_main(void *arg)
{
    threaded_probe_t *probe = (threaded_probe_t *)arg;

    if (!probe) {
        return NULL;
    }

    probe_log_thread_context("start");
    probe->rc = run_probe(probe->host,
                          probe->port,
                          probe->timeout_ms,
                          probe->attempt);
    probe_log_thread_context("done");
    return NULL;
}

static int run_threaded_probe(const char *host, const char *port,
                              uint32_t timeout_ms, unsigned int attempt)
{
    pthread_attr_t attr;
    pthread_t tid;
    threaded_probe_t probe;
    int ret;

    memset(&probe, 0, sizeof(probe));
    probe.host = host;
    probe.port = port;
    probe.timeout_ms = timeout_ms;
    probe.attempt = attempt;
    probe.rc = AGENT_ERROR_NETWORK;

    ret = pthread_attr_init(&attr);
    if (ret != 0) {
        probe_log("thread attr_init failed ret=%d", ret);
        return AGENT_ERROR;
    }

    ret = pthread_attr_setstacksize(&attr,
                                    TLS_PROBE_AGENT_WORKER_STACK_SIZE);
    if (ret == 0) {
        ret = pthread_create(&tid, &attr, threaded_probe_main, &probe);
    }
    pthread_attr_destroy(&attr);

    if (ret != 0) {
        probe_log("thread create failed ret=%d stack_request=%u",
                  ret, TLS_PROBE_AGENT_WORKER_STACK_SIZE);
        return AGENT_ERROR;
    }

    ret = pthread_join(tid, NULL);
    if (ret != 0) {
        probe_log("thread join failed ret=%d", ret);
        return AGENT_ERROR;
    }

    return probe.rc;
}

static int parse_positive_uint(const char *value, unsigned int *result)
{
    unsigned long parsed;
    char *end = NULL;

    if (!value || !result || value[0] == '\0') {
        return -1;
    }

    errno = 0;
    parsed = strtoul(value, &end, 10);
    if (errno != 0 || !end || *end != '\0' || parsed == 0 ||
        parsed > UINT_MAX) {
        return -1;
    }

    *result = (unsigned int)parsed;
    return 0;
}

int main(int argc, char *argv[])
{
    const char *host = "api.deepseek.com";
    const char *port = "443";
    unsigned int repeat = CONFIG_TLS_PROBE_REPEAT;
    unsigned int attempt;
    unsigned int parsed;
    unsigned int successes = 0;
    int threaded = 0;
    int positional = 0;
    int index;
    int rc = AGENT_ERROR_NETWORK;

    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--thread") == 0) {
            threaded = 1;
        } else if (strcmp(argv[index], "--repeat") == 0) {
            if (index + 1 >= argc ||
                parse_positive_uint(argv[++index], &parsed) != 0) {
                printf("usage: tls_probe [--thread] [host] [port] "
                       "[--repeat N]\n");
                return EXIT_FAILURE;
            }
            repeat = parsed;
        } else if (argv[index][0] == '-') {
            printf("usage: tls_probe [--thread] [host] [port] "
                   "[--repeat N]\n");
            return EXIT_FAILURE;
        } else if (positional == 0) {
            host = argv[index];
            positional++;
        } else if (positional == 1) {
            port = argv[index];
            positional++;
        } else {
            printf("usage: tls_probe [--thread] [host] [port] "
                   "[--repeat N]\n");
            return EXIT_FAILURE;
        }
    }

    if (repeat == 0) {
        repeat = 1;
    }

    probe_log("=== TLS Probe ===");
    probe_log("target=%s:%s tls=1.2 repeat=%u", host, port, repeat);
    probe_log("mode=%s", threaded ? "pthread worker (64 KiB stack)" :
                                "caller task");
    probe_log("probe uses cAGENT openvela runtime; no HTTP/API key/LVGL/MCP");

    for (attempt = 1; attempt <= repeat; attempt++) {
        if (threaded) {
            rc = run_threaded_probe(host,
                                    port,
                                    CONFIG_TLS_PROBE_TIMEOUT_MS,
                                    attempt);
        } else {
            rc = run_probe(host, port, CONFIG_TLS_PROBE_TIMEOUT_MS, attempt);
        }
        if (rc == AGENT_OK) {
            successes++;
        }
    }

    probe_log("result successes=%u/%u", successes, repeat);
    return successes == repeat ? EXIT_SUCCESS : EXIT_FAILURE;
}
