# PROTO01 protocol unit tests — pure CSV framing/parsing/serialization, plus
# dispatch/handshake/idempotency over the real proto layer with stubbed
# motors/tmc and ESP.
#
#   make test   compile with the host C compiler and run both suites (no ESP-IDF,
#               no hardware).
#   make ubsan  the same suites under UndefinedBehaviourSanitizer.

CC      ?= cc
ROOT    := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))../..
PROTO   := $(ROOT)/main/proto
STUBS   := stubs

CFLAGS  := -std=c11 -O2 -Wall -Wextra \
           -I$(STUBS) -I$(ROOT)/main -I$(PROTO) \
           -I$(ROOT)/main/motors -I$(ROOT)/main/tmc -I$(ROOT)/main/config \
           -I$(ROOT)/main/ds18b20

UBSAN_CFLAGS := $(CFLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined

# The dispatch test injects a deterministic disconnect mid-chunk via a hook.
DISPATCH_CFLAGS      := $(CFLAGS) -DPROTO_TEST_HOOK
DISPATCH_UBSAN_CFLAGS := $(UBSAN_CFLAGS) -DPROTO_TEST_HOOK

# Pure core (framing + parse + serialize).
PURE_SRCS := $(PROTO)/proto_line.c $(PROTO)/proto_csv.c

# Dispatch/handlers/session/frame, linked against the motors/tmc + ESP stubs.
DISPATCH_SRCS := $(PURE_SRCS) \
                 $(PROTO)/proto_session.c $(PROTO)/proto_dispatch.c \
                 $(PROTO)/proto_frame.c \
                 $(PROTO)/proto_capabilities.c $(PROTO)/proto_state.c \
                 $(PROTO)/proto_action.c $(PROTO)/proto_operation.c \
                 stubs.c

# Header dependencies (production + stubs): a change to any header recompiles the
# affected binaries (EAF20).
HEADERS := \
  $(PROTO)/proto.h $(PROTO)/proto_line.h $(PROTO)/proto_csv.h \
  $(PROTO)/proto_internal.h \
  $(ROOT)/main/config/config.h \
  $(ROOT)/main/motors/motors.h \
  $(ROOT)/main/tmc/tmc.h \
  $(ROOT)/main/ds18b20/ds18b20.h \
  $(wildcard $(STUBS)/*.h) $(wildcard $(STUBS)/*/*.h)

.PHONY: test ubsan clean

test: test_proto test_dispatch
	./test_proto
	./test_dispatch

ubsan: test_proto_ubsan test_dispatch_ubsan
	./test_proto_ubsan
	./test_dispatch_ubsan

test_proto: test_proto.c $(PURE_SRCS) $(HEADERS)
	$(CC) $(CFLAGS) test_proto.c $(PURE_SRCS) -o $@

test_dispatch: test_dispatch.c $(DISPATCH_SRCS) $(HEADERS)
	$(CC) $(DISPATCH_CFLAGS) test_dispatch.c $(DISPATCH_SRCS) -o $@

test_proto_ubsan: test_proto.c $(PURE_SRCS) $(HEADERS)
	$(CC) $(UBSAN_CFLAGS) test_proto.c $(PURE_SRCS) -o $@

test_dispatch_ubsan: test_dispatch.c $(DISPATCH_SRCS) $(HEADERS)
	$(CC) $(DISPATCH_UBSAN_CFLAGS) test_dispatch.c $(DISPATCH_SRCS) -o $@

clean:
	rm -f test_proto test_dispatch test_proto_ubsan test_dispatch_ubsan
