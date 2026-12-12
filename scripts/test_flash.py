import contextlib
import io
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import flash


class FakeResponse:
    def __init__(self, status=200):
        self.status = status

    def __enter__(self):
        return self

    def __exit__(self, *args):
        return False


class FlashTests(unittest.TestCase):
    def test_request_flash_ok(self):
        with patch.object(flash.urllib.request, "urlopen", return_value=FakeResponse(200)) as u:
            flash.request_flash()
        req = u.call_args.args[0]
        self.assertEqual(req.full_url, "http://192.168.8.1:11111/service/flash")
        self.assertEqual(req.get_method(), "POST")

    def test_request_flash_http_error(self):
        with patch.object(flash.urllib.request, "urlopen", return_value=FakeResponse(500)):
            with self.assertRaises(flash.FlashError):
                flash.request_flash()

    def test_request_flash_unreachable(self):
        with patch.object(flash.urllib.request, "urlopen", side_effect=OSError("conn refused")):
            with self.assertRaises(flash.FlashError):
                flash.request_flash()

    def test_wait_for_rom_found(self):
        with patch.object(flash, "list_ports", return_value=["rom"]), \
             patch.object(flash, "probe_rom", return_value=(True, "")) as probe:
            self.assertEqual(flash.wait_for_rom(), "rom")
            self.assertEqual(probe.call_args.args[0], "rom")

    def test_wait_for_rom_multiple_rejected(self):
        with patch.object(flash, "list_ports", return_value=["a", "b"]), \
             patch.object(flash, "probe_rom") as probe:
            with self.assertRaises(flash.FlashError):
                flash.wait_for_rom()
            probe.assert_not_called()

    def test_wait_for_rom_timeout(self):
        with patch.object(flash, "list_ports", return_value=[]):
            with self.assertRaisesRegex(flash.FlashError, "ROM did not respond"):
                flash.wait_for_rom(timeout=0.01)

    def run_flow(self, args, build_result=0, flash_error=None, rom_error=None, flash_result=0):
        events = []
        def call(command):
            events.append(command[-1])
            return build_result if command[-1] == "build" else flash_result
        def req_flash():
            events.append("request_flash")
            if flash_error:
                raise flash_error
        def rom():
            events.append("rom")
            if rom_error:
                raise rom_error
            return "rom-port"
        with patch.object(flash.subprocess, "call", side_effect=call), \
             patch.object(flash, "request_flash", side_effect=req_flash), \
             patch.object(flash, "wait_for_rom", side_effect=rom):
            result = flash.main(args)
        return result, events

    def test_build_failure_never_touches_device(self):
        self.assertEqual(self.run_flow([], build_result=2), (2, ["build"]))

    def test_lost_ack_or_already_rom_can_flash(self):
        self.assertEqual(self.run_flow([], flash_error=flash.FlashError("unreachable")),
                         (0, ["build", "request_flash", "rom", "flash"]))

    def test_rom_failure_never_flashes(self):
        self.assertEqual(self.run_flow([], rom_error=flash.FlashError("no ROM")),
                         (1, ["build", "request_flash", "rom"]))

    def test_download_skips_request_and_propagates_flash_failure(self):
        self.assertEqual(self.run_flow(["--download"], flash_result=3),
                         (3, ["build", "rom", "flash"]))

    def test_enter_only_never_builds_or_flashes(self):
        self.assertEqual(self.run_flow(["--enter-only"]), (0, ["request_flash", "rom"]))


if __name__ == "__main__":
    with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
        result = unittest.main(exit=False)
    print("%d tests; failures=%d errors=%d" %
          (result.result.testsRun, len(result.result.failures), len(result.result.errors)))
    for test, detail in result.result.failures + result.result.errors:
        print(test, detail)
    sys.exit(not result.result.wasSuccessful())
