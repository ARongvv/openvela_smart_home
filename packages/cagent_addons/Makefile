############################################################################
# packages/cagent_addons/Makefile
#
# cAGENT addon package for NuttX/openvela.
# Layering: src/node builds without CAGENT; src/glue and src/mcp require it.
############################################################################

include $(APPDIR)/Make.defs

CFLAGS += ${INCDIR_PREFIX}$(CURDIR)/include

# Protocol layer: no CAGENT dependency
ifeq ($(CONFIG_CAGENT_ADDONS_NODE),y)
CFLAGS += -DCAGENT_ADDONS_MAX_NODE_COMMANDS=$(CONFIG_CAGENT_ADDONS_MAX_NODE_COMMANDS)
CFLAGS += -DCAGENT_ADDONS_RECV_BUF_SIZE=$(CONFIG_CAGENT_ADDONS_RECV_BUF_SIZE)
CSRCS += src/node/ws_frame.c
CSRCS += src/node/node_proto.c
endif

ifeq ($(CONFIG_CAGENT_ADDONS_NODE_CLIENT),y)
CSRCS += src/node/node_client.c
endif

# Glue layer: requires CAGENT
ifeq ($(CONFIG_CAGENT_ADDONS_NODE_GATEWAY),y)
CFLAGS += -DCAGENT_ADDONS_MAX_NODES=$(CONFIG_CAGENT_ADDONS_MAX_NODES)
CFLAGS += -DCAGENT_ADDONS_MAX_PENDING=$(CONFIG_CAGENT_ADDONS_MAX_PENDING)
CFLAGS += -DCAGENT_ADDONS_INVOKE_TIMEOUT_MS=$(CONFIG_CAGENT_ADDONS_INVOKE_TIMEOUT_MS)
CSRCS += src/node/node_gateway.c
CSRCS += src/glue/remote_tool.c
endif

ifeq ($(CONFIG_CAGENT_ADDONS_MCP),y)
CFLAGS += -DCAGENT_ADDONS_MCP_RESPONSE_BUF_SIZE=$(CONFIG_CAGENT_ADDONS_MCP_RESPONSE_BUF_SIZE)
CSRCS += src/mcp/mcp_bridge.c
endif

MODULE = $(CONFIG_CAGENT_ADDONS)

include $(APPDIR)/Application.mk
