import importlib.util
import io
from pathlib import Path
import unittest

path = Path(__file__).resolve().parents[1] / "tools/press_view.py"
spec = importlib.util.spec_from_file_location("buddy_press_view", path)
viewer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(viewer)


class FakeClock:
    now = 0

    def __call__(self):
        return self.now


class FakeSerial:
    def __init__(self, chunks, clock, *, endless=False, open_error=None):
        self.chunks = iter(chunks)
        self.clock = clock
        self.endless = endless
        self.open_error = open_error
        self.writes = []
        self.closed = False

    in_waiting = 4096

    def open(self):
        if self.open_error:
            raise self.open_error

    def write(self, data):
        self.writes.append(data)

    def flush(self):
        pass

    def read(self, size):
        self.clock.now += .25
        try:
            data = next(self.chunks)
        except StopIteration:
            if self.endless:
                return b""
            raise KeyboardInterrupt
        if isinstance(data, BaseException):
            raise data
        return data

    def close(self):
        self.closed = True


class PressViewTests(unittest.TestCase):
    def test_mixed_fragmented_stream_shows_only_detector_states(self):
        out = io.StringIO()
        display = viewer.PressDisplay(out)
        chunks = [b"PRESS_RESET keep light contact\r\nHR: 70 bpm | SpO2: 99%\n",
                  b"RAW ir=60000\nRX type=1 seq=4\nPRESS event=learn",
                  b"ing baseline_state=collecting\nPRESS event=learning\n",
                  b"PRESS event=ready\nPRESS event=candidate\nPRESS event=sos\n",
                  b"PRESS event=sos\nPRESS event=released\n"]
        for chunk in chunks:
            display.feed(chunk)
        text = out.getvalue()
        self.assertIn("READY — no press detected", text)
        self.assertEqual(text.count("LEARNING"), 1)
        self.assertEqual(text.count("PRESS DETECTED — SOS requested"), 2)
        self.assertIn("RELEASE DETECTED", text)
        for noise in ["HR:", "SpO2", "RAW", "RX type=", "candidate", "threshold"]:
            self.assertNotIn(noise, text)

    def test_old_ready_and_partial_event_cannot_claim_readiness(self):
        out = io.StringIO()
        display = viewer.PressDisplay(out)
        display.feed(b"PRESS event=ready\nPRESS_RESET keep light contact\nPRESS event=ready")
        self.assertNotIn("READY — no press detected", out.getvalue())
        display.feed(b"\n")
        self.assertIn("READY — no press detected", out.getvalue())
        display.feed(b"GLOVE v1 node=1\nPRESS event=ready\n")
        self.assertFalse(display.acknowledged)

    def test_contact_return_does_not_invent_detector_readiness(self):
        out = io.StringIO()
        display = viewer.PressDisplay(out)
        display.feed(b"PRESS_RESET start\nSTATUS local_online=1 contact=0\n")
        display.feed(b"STATUS local_online=1 contact=1\n")
        self.assertIn("NO CONTACT", out.getvalue())
        self.assertNotIn("READY — no press detected", out.getvalue())
        display.feed(b"PRESS event=canceled\nSTATUS local_online=0 contact=0\n")
        self.assertIn("NO PRESS CONFIRMED", out.getvalue())
        self.assertIn("SENSOR UNAVAILABLE", out.getvalue())

    def test_oversized_serial_line_is_bounded_and_not_reinterpreted(self):
        out = io.StringIO()
        display = viewer.PressDisplay(out)
        display.feed(b"PRESS_RESET start\n" + b"x" * 9000)
        self.assertLessEqual(len(display.pending), 8192)
        display.feed(b"PRESS event=sos\nPRESS event=ready\n")
        self.assertNotIn("PRESS DETECTED", out.getvalue())
        self.assertIn("READY — no press detected", out.getvalue())

    def run_view(self, chunks, **options):
        clock = FakeClock()
        serial = FakeSerial(chunks, clock, **options)
        out, messages = io.StringIO(), io.StringIO()
        result = viewer.run_view(lambda **kw: serial, "test port", output=out,
                                 messages=messages, clock=clock)
        return result, serial, out.getvalue(), messages.getvalue()

    def test_session_only_resets_detection_and_restores_compact_output(self):
        code, serial, out, messages = self.run_view(
            [b"PRESS_RESET start\nPRESS event=ready\n", b"PRESS event=sos\n"])
        self.assertEqual(code, 0)
        self.assertEqual(serial.writes, [b"debug on\npress-reset\n", b"debug off\n"])
        self.assertFalse(serial.dtr)
        self.assertFalse(serial.rts)
        self.assertTrue(serial.closed)
        self.assertIn("PRESS DETECTED", out)
        self.assertIn("nothing is saved", messages)

    def test_retry_handles_bridge_reset_without_repeated_baseline_resets(self):
        code, serial, _, _ = self.run_view(
            [b"GLOVE v1 node=1\n"] + [b""] * 10 + [b"PRESS_RESET start\nPRESS event=ready\n"])
        self.assertEqual(code, 0)
        self.assertEqual(serial.writes.count(b"debug on\npress-reset\n"), 2)

    def test_missing_reset_ack_fails_with_no_false_ready(self):
        code, serial, out, messages = self.run_view([], endless=True)
        self.assertEqual(code, 2)
        self.assertTrue(serial.closed)
        self.assertEqual(serial.writes.count(b"debug on\npress-reset\n"), 3)
        self.assertNotIn("READY — no press detected", out)
        self.assertIn("No press-reset acknowledgement", messages)

    def test_disconnect_and_busy_port_are_reported_and_closed(self):
        for chunks, options in [([b"PRESS_RESET start\n", OSError("unplugged")], {}),
                                ([], {"open_error": OSError("port locked")})]:
            code, serial, _, messages = self.run_view(chunks, **options)
            self.assertEqual(code, 2)
            self.assertTrue(serial.closed)
            self.assertIn("Close other serial monitors", messages)
            if options:
                self.assertEqual(serial.writes, [])


if __name__ == "__main__":
    unittest.main()
