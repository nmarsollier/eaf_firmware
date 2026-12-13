# EAF motors host regression tests (F7/F8 deterministic).
# Compiles the production motors C with mocked FreeRTOS/ESP-IDF/RMT/TMC and runs
# the reservation/generation/cancellation scenarios from PROTO01_SPECIFICATION §9.
#
# Run from the repository root:
#   make -f test/host/Makefile run

CC ?= cc
CFLAGS := -std=c11 -Wall -Wextra -DMOTORS_TEST_HOOK \
          -Itest/host/include -Imain/motors -Imain/config

MOTORS_SRC := \
  main/motors/motors_command_queue.c \
  main/motors/motors_current_state.c \
  main/motors/motors_enable.c \
  main/motors/motors_error.c \
  main/motors/motors_hw.c \
  main/motors/motors_init.c \
  main/motors/motors_move.c \
  main/motors/motors_motion_task.c \
  main/motors/motors_power.c \
  main/motors/motors_rmt.c \
  main/motors/motors_stop.c \
  main/motors/motors_transition.c

# Header dependencies: a change to any production or stub header recompiles the
# affected binaries (EAF20).
HEADERS := \
  main/config/config.h \
  main/motors/motors.h \
  main/motors/motors_internal.h \
  $(wildcard test/host/include/*.h) \
  $(wildcard test/host/include/*/*.h)

BIN := test/host/test_motors
UBSAN_BIN := test/host/test_motors_ubsan

$(BIN): $(MOTORS_SRC) test/host/stubs.c test/host/test_motors.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ $(MOTORS_SRC) test/host/stubs.c test/host/test_motors.c

$(UBSAN_BIN): $(MOTORS_SRC) test/host/stubs.c test/host/test_motors.c $(HEADERS)
	$(CC) $(CFLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined \
	    -o $@ $(MOTORS_SRC) test/host/stubs.c test/host/test_motors.c

run: $(BIN)
	./$(BIN)

ubsan: $(UBSAN_BIN)
	./$(UBSAN_BIN)

clean:
	rm -f $(BIN) $(UBSAN_BIN)

.PHONY: run ubsan clean
