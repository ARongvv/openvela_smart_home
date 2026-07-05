#include "../agent/smart_home_agent.h"
#include "../config/smart_home_config.h"
#include "../net/smart_home_network.h"
#include "../ui/smart_home_ui.h"
#ifdef CONFIG_SMART_HOME_DEMO_UI_LVGL
#include "../ui/lvgl/smart_home_lvgl.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <syslog.h>

int main(int argc, char *argv[])
{
    smart_home_agent_app_t app;
    smart_home_network_status_t network_status;
    int network_ret;
    int ret;

    printf("=== Smart Home Agent Demo ===\n");
    printf("backend: %s%s model=%s\n",
           SMART_HOME_DEMO_HOST,
           SMART_HOME_DEMO_PATH,
           SMART_HOME_DEMO_MODEL);
    if (argc > 1) {
        printf("input: %s\n\n", argv[1]);
    } else {
#ifdef CONFIG_SMART_HOME_DEMO_UI_LVGL
        printf("starting LVGL UI\n\n");
#else
        printf("type 'quit' to exit\n\n");
#endif
    }

    /* Initialize the platform network before initializing the agent.
     * ESP32-S3 uses Wi-Fi (wlan0), while goldfish uses Ethernet (eth0).
     * Continue on failure so the UI can still show diagnostics.
     */

    network_ret = smart_home_network_init(&network_status);
    if (network_ret < 0) {
        syslog(LOG_WARNING, "Network init failed: %d. "
               "Continuing with existing network.\n", network_ret);
        fprintf(stderr,
                "Network init failed: %d (continuing)\n",
                network_ret);
    }

    ret = smart_home_agent_app_init(&app);
    if (ret != AGENT_OK) {
        fprintf(stderr, "smart_home_agent_app_init failed: %d\n", ret);
        return EXIT_FAILURE;
    }
    smart_home_agent_app_set_network_status(&app, &network_status);

#ifdef CONFIG_SMART_HOME_DEMO_UI_LVGL
    if (argc > 1) {
        ret = smart_home_ui_run_once(&app, argv[1]);
    } else {
        ret = smart_home_lvgl_run(&app, NULL);
    }
#else
    if (argc > 1) {
        ret = smart_home_ui_run_once(&app, argv[1]);
    } else {
        ret = smart_home_ui_run(&app);
    }
#endif

    smart_home_agent_app_deinit(&app);
    return ret == AGENT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
