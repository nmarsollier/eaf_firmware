#!/usr/bin/env python3
"""Build first, request download mode over HTTP, confirm the ROM, then flash.

Flashing is independent of application-level device identity: this script never
validates device_id, device_type, board identity or firmware version, and does
not check that the installed firmware or its protocol matches the firmware being
flashed. The operator connects the intended ESP32 and selects the firmware; the
script only performs the operations needed to flash it (protocol communication,
ROM entry/detection, and the build/flash results).

Download mode is requested over the device's USB Ethernet (NCM) link: an HTTP
POST to the Alpaca service endpoint /service/flash reboots the device into the
ROM download device.
"""
import argparse
import glob
import subprocess
import sys
import time
import urllib.request

# The device's USB Ethernet static IP (matches USB_NET_IP_STR in
# main/usb_net/usb_net_internal.h) and the Alpaca service port (ALPACA_DEFAULT_PORT).
DEVICE_IP = "192.168.8.1"
SERVICE_PORT = 11111


class FlashError(Exception):
    pass


def list_ports():
    # The app is a USB Ethernet (NCM) device. The ROM download mode re-enumerates
    # as a USB-Serial/JTAG device (usbserial) after the flash endpoint, or as the
    # native USB (usbmodem) after a manual BOOT+RESET.
    return sorted(glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/cu.usbserial-*"))


def request_flash():
    """POST /service/flash to enter ROM download mode. No identity validation."""
    url = "http://%s:%d/service/flash" % (DEVICE_IP, SERVICE_PORT)
    req = urllib.request.Request(url, data=b"", method="POST")
    try:
        with urllib.request.urlopen(req, timeout=5) as resp:
            if resp.status != 200:
                raise FlashError("flash endpoint returned HTTP %d" % resp.status)
    except FlashError:
        raise
    except Exception as exc:
        raise FlashError("flash endpoint unreachable at %s: %s" % (url, exc))


def probe_rom(port, timeout):
    # No reset and no RAM stub: only synchronize with the ROM. The MAC is read
    # purely as a ROM-communication check and never used for identity validation.
    result = subprocess.run(
        [sys.executable, "-m", "esptool", "--chip", "esp32s3", "--port", port,
         "--before", "no-reset", "--after", "no-reset", "--no-stub",
         "--connect-attempts", "1", "read-mac"],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=timeout)
    return result.returncode == 0, result.stdout.strip()


def wait_for_rom(timeout=15):
    deadline = time.monotonic() + timeout
    last_error = "no USB serial port available"
    while time.monotonic() < deadline:
        ports = list_ports()
        if len(ports) > 1:
            raise FlashError("multiple USB serial ports appeared; refusing to guess")
        if ports:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            try:
                ready, last_error = probe_rom(ports[0], min(4, remaining))
                if ready:
                    return ports[0]
            except subprocess.TimeoutExpired:
                last_error = "ROM synchronization timed out on %s" % ports[0]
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
    args = parser.parse_args(argv)
    try:
        if not args.enter_only:
            result = subprocess.call(["idf.py", "build"])
            if result:
                return result
        if not args.download:
            print("requesting bootloader on %s:%d" % (DEVICE_IP, SERVICE_PORT), flush=True)
            try:
                request_flash()
            except (FlashError, OSError) as exc:
                # The ROM may already be running, or USB may vanish before the
                # response. Only a successful ROM handshake permits flashing.
                print("command response unavailable (%s); checking ROM" % exc, flush=True)
        port = wait_for_rom()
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
