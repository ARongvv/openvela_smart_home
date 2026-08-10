include $(APPDIR)/Make.defs

MODULE = y

ifneq ($(CONFIG_BOX3_SENSOR_TEST),)
  MAINSRC   += src/box3_sensor_test_main.c
  PROGNAME  += box3_sensor_test
  PRIORITY  += $(CONFIG_BOX3_SENSOR_TEST_PRIORITY)
  STACKSIZE += $(CONFIG_BOX3_SENSOR_TEST_STACKSIZE)
endif

include $(APPDIR)/Application.mk
