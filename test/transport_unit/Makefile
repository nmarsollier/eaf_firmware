# USB transport unit tests — the real usb_cdc implementation (init/rx/tx)
# compiled with minimal TinyUSB and FreeRTOS stubs.
#
#   make test   compile with the host C compiler and run (no ESP-IDF, no HW).

CC      ?= cc
ROOT    := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))../..
USB     := $(ROOT)/main/usb_cdc
STUBS   := stubs

CFLAGS  := -std=c11 -O2 -Wall -Wextra \
           -I$(STUBS) -I$(ROOT)/main -I$(USB)

UBSAN_CFLAGS := $(CFLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined

SRCS    := $(USB)/usb_cdc_init.c $(USB)/usb_cdc_rx.c $(USB)/usb_cdc_tx.c \
           stubs.c

# Header dependencies (production + stubs): a change to any header recompiles the
# affected binaries (EAF20).
HEADERS := \
  $(USB)/usb_cdc.h $(USB)/usb_cdc_internal.h \
  $(wildcard $(STUBS)/*.h) $(wildcard $(STUBS)/*/*.h)

.PHONY: test ubsan clean

test: test_transport
	./test_transport

ubsan: test_transport_ubsan
	./test_transport_ubsan

test_transport: test_transport.c $(SRCS) $(HEADERS)
	$(CC) $(CFLAGS) test_transport.c $(SRCS) -o $@

test_transport_ubsan: test_transport.c $(SRCS) $(HEADERS)
	$(CC) $(UBSAN_CFLAGS) test_transport.c $(SRCS) -o $@

clean:
	rm -f test_transport test_transport_ubsan
