include $(APPDIR)/Make.defs

MODULE = y

ifneq ($(CONFIG_SMART_HOME_MCP_PROBE),)
  MAINSRC   += mcp_probe_main.c
  CSRCS     += ../smart_home/src/addons/smart_home_mcp_bridge.c
  PROGNAME  += mcp_probe
  PRIORITY  += $(CONFIG_SMART_HOME_MCP_PROBE_PRIORITY)
  STACKSIZE += $(CONFIG_SMART_HOME_MCP_PROBE_STACKSIZE)
  CFLAGS    += ${INCDIR_PREFIX}$(CURDIR)/../smart_home/src/addons
  CFLAGS    += ${INCDIR_PREFIX}$(APPDIR)/packages/cAGENT/src/runtime
  CFLAGS    += -DSMART_HOME_MCP_PROBE_DIAG=1
endif

include $(APPDIR)/Application.mk
