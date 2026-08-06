if(CONFIG_SMART_HOME_MCP_PROBE)
  nuttx_add_application(
    NAME mcp_probe
    SRCS
      mcp_probe_main.c
      ${CMAKE_CURRENT_LIST_DIR}/../smart_home/src/addons/smart_home_mcp_bridge.c
    INCLUDE_DIRECTORIES
      ${CMAKE_CURRENT_LIST_DIR}/../smart_home/src/addons
      ${NUTTX_APPS_DIR}/packages/cAGENT/src/runtime
    DEPENDS cagent cagent_addons
    DEFINITIONS SMART_HOME_MCP_PROBE_DIAG=1
    STACKSIZE ${CONFIG_SMART_HOME_MCP_PROBE_STACKSIZE}
    PRIORITY ${CONFIG_SMART_HOME_MCP_PROBE_PRIORITY}
  )
endif()
