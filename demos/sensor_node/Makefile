include $(APPDIR)/Make.defs

MODULE = y

ifneq ($(CONFIG_SENSOR_NODE_DEMO),)
  MAINSRC   += src/sensor_node_main.c
  CSRCS     += src/sensor_node_app.c
  CSRCS     += src/sensor_node_config.c
  CSRCS     += src/sensor_node_device.c
  CSRCS     += src/sensor_node_tools.c
  PROGNAME  += sensor_node
  PRIORITY  += $(CONFIG_SENSOR_NODE_PRIORITY)
  STACKSIZE += $(CONFIG_SENSOR_NODE_STACKSIZE)
endif

include $(APPDIR)/Application.mk
