/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cagent_addons/errors.h"
#include "sensor_node_app.h"

#ifndef CONFIG_SENSOR_NODE_CONFIG_PATH
#define CONFIG_SENSOR_NODE_CONFIG_PATH "/data/sensor_node.json"
#endif

static volatile sig_atomic_t g_stop_requested;

#ifdef CONFIG_SENSOR_NODE_AUTOCONFIG
static int create_default_config(const char *path)
{
    char buffer[512];
    const char *cursor;
    int fd;
    int length;
    size_t remaining;

    if (access(path, F_OK) == 0)
    {
        return 0;
    }

    if (errno != ENOENT)
    {
        return -errno;
    }

    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0)
    {
        return -errno;
    }

    length = snprintf(buffer, sizeof(buffer),
                      "{\n"
                      "  \"version\": 1,\n"
                      "  \"endpoint\": \"%s\",\n"
                      "  \"auth_token\": \"%s\",\n"
                      "  \"node_id\": \"%s\",\n"
                      "  \"display_name\": \"%s\",\n"
                      "  \"profile\": \"%s\",\n"
                      "  \"temperature_c\": %s,\n"
                      "  \"fault\": { \"command\": \"\", \"mode\": \"none\", "
                      "\"delay_ms\": 0 }\n"
                      "}\n",
                      CONFIG_SENSOR_NODE_AUTOCONFIG_ENDPOINT,
                      CONFIG_SENSOR_NODE_AUTOCONFIG_TOKEN,
                      CONFIG_SENSOR_NODE_AUTOCONFIG_NODE_ID,
                      CONFIG_SENSOR_NODE_AUTOCONFIG_DISPLAY_NAME,
                      CONFIG_SENSOR_NODE_AUTOCONFIG_PROFILE,
                      CONFIG_SENSOR_NODE_AUTOCONFIG_TEMPERATURE_C);
    if (length < 0 || (size_t)length >= sizeof(buffer))
    {
        close(fd);
        unlink(path);
        return -EOVERFLOW;
    }

    cursor = buffer;
    remaining = (size_t)length;
    while (remaining > 0)
    {
        ssize_t written = write(fd, cursor, remaining);

        if (written < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }

            int error_code = errno;

            close(fd);
            unlink(path);
            return -error_code;
        }

        if (written == 0)
        {
            close(fd);
            unlink(path);
            return -EIO;
        }

        cursor += written;
        remaining -= written;
    }

    if (close(fd) != 0)
    {
        unlink(path);
        return -EIO;
    }

    printf("sensor_node: generated default configuration at %s\n", path);
    return 0;
}
#endif

static void stop_signal(int signal_number)
{
    (void)signal_number;
    g_stop_requested = 1;
}

int main(int argc, char *argv[])
{
    const char *config_path = argc > 1 ? argv[1] : CONFIG_SENSOR_NODE_CONFIG_PATH;
    sensor_node_app_t *app;
    int rc;
    g_stop_requested = 0;
    if (argc > 2) {
        fprintf(stderr, "usage: sensor_node [config.json]\n");
        return EXIT_FAILURE;
    }
#ifdef CONFIG_SENSOR_NODE_AUTOCONFIG
    if (argc == 1)
    {
        rc = create_default_config(config_path);
        if (rc < 0)
        {
            fprintf(stderr, "sensor_node: could not create %s: %s (%d)\n",
                    config_path, strerror(-rc), rc);
            return EXIT_FAILURE;
        }
    }
#endif
    app = sensor_node_app_create(config_path, &rc);
    if (!app) {
        fprintf(stderr, "sensor_node: invalid config or initialization failed "
                        "for %s: %s (%d)\n",
                config_path, caddons_error_code(rc), rc);
        return EXIT_FAILURE;
    }
    signal(SIGINT, stop_signal);
    signal(SIGTERM, stop_signal);
    printf("sensor_node: node=%s endpoint=%s commands=%u config=%s\n",
           sensor_node_app_node_id(app), sensor_node_app_endpoint(app),
           (unsigned int)sensor_node_app_command_count(app), config_path);
    rc = sensor_node_app_start(app);
    if (rc != CADDONS_OK) {
        fprintf(stderr, "sensor_node: start failed: %s (%d)\n",
                caddons_error_code(rc), rc);
        sensor_node_app_destroy(app);
        return EXIT_FAILURE;
    }
    while (!g_stop_requested) sleep(1);
    sensor_node_app_stop(app);
    sensor_node_app_destroy(app);
    printf("sensor_node: stopped\n");
    return EXIT_SUCCESS;
}
