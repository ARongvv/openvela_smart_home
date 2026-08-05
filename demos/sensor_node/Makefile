include $(APPDIR)/Make.defs

MODULE = y

ifneq ($(CONFIG_SENSOR_NODE_DEMO),)
  MAINSRC   += src/sensor_node_main.c
  PROGNAME  += sensor_node
  PRIORITY  += $(CONFIG_SENSOR_NODE_PRIORITY)
  STACKSIZE += $(CONFIG_SENSOR_NODE_STACKSIZE)
endif

include $(APPDIR)/Application.mk
