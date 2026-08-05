if(CONFIG_SENSOR_NODE_DEMO)
  nuttx_add_application(
    NAME sensor_node
    SRCS
      src/sensor_node_main.c
      src/sensor_node_app.c
      src/sensor_node_config.c
      src/sensor_node_device.c
      src/sensor_node_tools.c
    DEPENDS cagent_addons
    STACKSIZE ${CONFIG_SENSOR_NODE_STACKSIZE}
    PRIORITY ${CONFIG_SENSOR_NODE_PRIORITY}
  )
endif()
