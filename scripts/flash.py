#!/usr/bin/env python3
"""Build first, request download mode, confirm the ROM, then flash one ESP32-S3.

Flashing is independent of application-level device identity: this script never
validates device_id, device_type, board identity or firmware version, and does
not check that the installed firmware or its protocol matches the firmware being
flashed. The operator connects the intended ESP32 and selects the firmware; the
script only performs the operations needed to flash it (port availability,
protocol communication, ROM entry/detection, and the build/flash results).

Download mode is requested with the CSV (PROTO01) protocol: a HANDSHAKE line
authorizes the session, then a BOOTLOADER line reboots into the ROM download
device. The handshake response's identity fields are never validated.
"""
import argparse
import glob
import os
import subprocess
import sys
import time

import serial


class FlashError(Exception):
    pass


def list_ports():
    return sorted(glob.glob("/dev/cu.usbmodem*"))


def pick_port(explicit=None):
    if explicit:
        return explicit
    ports = list_ports()
    if len(ports) != 1:
        raise FlashError("expected one USB serial port; found %s. Use PORT explicitly."
                         % (", ".join(ports) or "none"))
    return ports[0]


# Firmware responses are bounded by PROTO_MAX_LINE (512 bytes); refuse anything
# longer rather than grow the read buffer without bound.
MAX_RESPONSE_LINE = 512


def read_line(connection, deadline):
    data = bytearray()
    while time.monotonic() < deadline:
        byte = connection.read(1)
        if byte == b"\n":
            line = bytes(data)
            if line.endswith(b"\r"):
                line = line[:-1]
            return line.decode("utf-8", "replace")
        if byte:
            data.extend(byte)
            if len(data) > MAX_RESPONSE_LINE:
                raise ValueError("response line exceeds %d bytes" % MAX_RESPONSE_LINE)
    raise TimeoutError("no complete line")


def send_bootloader(port):
    # No identity validation: authorize the session with a CSV HANDSHAKE, then
    # send the CSV BOOTLOADER command. The operator selected the firmware
    # (flashing policy); the handshake response's device_type/device_id/
    # firmware_version are not checked. The ids are fixed (1, 2): there is a
    # single one-shot exchange per connection, so no idempotency tracking is
    # needed.
    handshake_id = 1
    bootloader_id = 2

    # Keep DTR and the parser session stable until the response or USB disconnect.
    with serial.Serial(port, baudrate=115200, timeout=0.1,
                       write_timeout=2, exclusive=True) as connection:
        connection.reset_input_buffer()

        handshake = ("0,%d,2\n" % handshake_id).encode()
        if connection.write(handshake) != len(handshake):
            raise FlashError("incomplete handshake write")
        deadline = time.monotonic() + 2
        while True:
            parts = read_line(connection, deadline).split(",")
            if len(parts) < 3 or parts[0] != "0" or parts[1] != str(handshake_id):
                continue  # stale/other response; wait for ours
            if parts[2] != "0":
                raise FlashError("handshake rejected: result=%s" % parts[2])
            break

        bootloader = ("22,%d\n" % bootloader_id).encode()
        if connection.write(bootloader) != len(bootloader):
            raise FlashError("incomplete bootloader command write")
        deadline = time.monotonic() + 2
        while True:
            parts = read_line(connection, deadline).split(",")
            if len(parts) < 3 or parts[0] != "22" or parts[1] != str(bootloader_id):
                continue
            if parts[2] == "0":
                print("bootloader command accepted", flush=True)
                return
            raise FlashError("bootloader rejected: result=%s" % parts[2])


def probe_rom(port, timeout):
    # No reset and no RAM stub: only synchronize with the ROM. The MAC is read
    # purely as a ROM-communication check and never used for identity validation.
    result = subprocess.run(
        [sys.executable, "-m", "esptool", "--chip", "esp32s3", "--port", port,
         "--before", "no-reset", "--after", "no-reset", "--no-stub",
         "--connect-attempts", "1", "read-mac"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=timeout)
    return result.returncode == 0, result.stdout.strip()


def wait_for_rom(original, timeout=15):
    deadline = time.monotonic() + timeout
    last_error = "no USB serial port available"
    while time.monotonic() < deadline:
        ports = list_ports()
        if len(ports) > 1:
            raise FlashError("multiple USB serial ports appeared; refusing to guess")
        # An explicit path may use a different device naming scheme.
        port = ports[0] if ports else (original if os.path.exists(original) else None)
        if port:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            try:
                ready, last_error = probe_rom(port, min(4, remaining))
                if ready:
                    return port
            except subprocess.TimeoutExpired:
                last_error = "ROM synchronization timed out on %s" % port
        time.sleep(min(0.25, max(0, deadline - time.monotonic())))
    raise FlashError("ESP32-S3 ROM did not respond. Close serial clients, or enter "
                     "download mode with BOOT/RESET and run make flash-download.\n"
                     + last_error)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--download", "-d", action="store_true",
                      help="board is already in download mode")
    mode.add_argument("--enter-only", action="store_true",
                      help="enter and verify download mode without building/flashing")
    parser.add_argument("port", nargs="?", default=os.environ.get("PORT"))
    args = parser.parse_args(argv)
    try:
        if not args.enter_only:
            result = subprocess.call(["idf.py", "build"])
            if result:
                return result
        port = pick_port(args.port)
        if not args.download:
            print("requesting bootloader on %s" % port, flush=True)
            try:
                send_bootloader(port)
            except (serial.SerialException, OSError, TimeoutError, ValueError) as exc:
                # ROM may already be running, or USB may vanish before the ACK.
                # Only a successful ROM handshake permits flashing in that case.
                print("command response unavailable (%s); checking ROM" % exc, flush=True)
        port = wait_for_rom(port)
        print("ESP32-S3 ROM confirmed on %s" % port, flush=True)
        if args.enter_only:
            return 0
        result = subprocess.call(["idf.py", "-p", port, "flash"])
        if result == 0:
            print("flash completed", flush=True)
        return result
    except (FlashError, OSError) as exc:
        print("flash: %s" % exc, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
