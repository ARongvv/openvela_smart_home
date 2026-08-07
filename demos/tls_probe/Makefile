include $(APPDIR)/Make.defs

MODULE = y

ifneq ($(CONFIG_TLS_PROBE),)
  MAINSRC   += tls_probe_main.c
  PROGNAME  += tls_probe
  PRIORITY  += $(CONFIG_TLS_PROBE_PRIORITY)
  STACKSIZE += $(CONFIG_TLS_PROBE_STACKSIZE)
  CFLAGS    += ${INCDIR_PREFIX}$(APPDIR)/packages/cAGENT/src/runtime
endif

include $(APPDIR)/Application.mk
