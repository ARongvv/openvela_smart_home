include $(APPDIR)/Make.defs

MODULE = y

ifneq ($(CONFIG_BOX3_LCD_TEST),)
  MAINSRC   += src/box3_lcd_test_main.c
  PROGNAME  += box3_lcd_test
  PRIORITY  += $(CONFIG_BOX3_LCD_TEST_PRIORITY)
  STACKSIZE += $(CONFIG_BOX3_LCD_TEST_STACKSIZE)
endif

include $(APPDIR)/Application.mk
