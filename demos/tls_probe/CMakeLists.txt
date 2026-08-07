if(CONFIG_TLS_PROBE)
  nuttx_add_application(
    NAME tls_probe
    SRCS tls_probe_main.c
    INCLUDE_DIRECTORIES
      ${NUTTX_APPS_DIR}/packages/cAGENT/src/runtime
    DEPENDS cagent
    STACKSIZE ${CONFIG_TLS_PROBE_STACKSIZE}
    PRIORITY ${CONFIG_TLS_PROBE_PRIORITY}
  )
endif()
