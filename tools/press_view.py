#!/usr/bin/env python3
"""Quiet detector-state view. Never record, flash firmware, or enable alerts."""
import argparse
import math
import os
import sys
import time


class PressDisplay:
    def __init__(self, output):
        self.output = output
        self.pending = bytearray()
        self.discarding = False
        self.acknowledged = False
        self.last = None

    def emit(self, message, *, repeat=False):
        if repeat or message != self.last:
            print(message, file=self.output, flush=True)
            self.last = message

    def feed(self, data):
        self.pending.extend(data)
        while b"\n" in self.pending:
            raw, _, remaining = self.pending.partition(b"\n")
            self.pending = bytearray(remaining)
            if not self.discarding and len(raw) <= 8192:
                self.line(raw.decode("utf-8", errors="replace").strip())
            self.discarding = False
        if len(self.pending) > 8192:
            self.pending.clear()
            self.discarding = True

    def line(self, line):
        if line.startswith("GLOVE v1 "):
            self.acknowledged = False
            self.emit("WAITING FOR DETECTOR STATUS")
        elif line.startswith("PRESS_RESET "):
            self.acknowledged = True
            self.emit("WAITING FOR READY — keep light contact")
        elif self.acknowledged and line.startswith("PRESS "):
            fields = dict(part.split("=", 1) for part in line.split() if "=" in part)
            event = fields.get("event")
            states = {
                "learning": "LEARNING — keep light contact",
                "ready": "READY — no press detected",
                "sos": "PRESS DETECTED — SOS requested",
                "released": "RELEASE DETECTED — wait for READY",
                "canceled": "NO PRESS CONFIRMED — relax and wait for READY",
                "contact_lost": "NO CONTACT — place finger on sensor",
            }
            if event in states:
                self.emit(states[event], repeat=event == "sos")
        elif self.acknowledged and line.startswith("STATUS "):
            fields = dict(part.split("=", 1) for part in line.split() if "=" in part)
            if fields.get("local_online") == "0":
                self.emit("SENSOR UNAVAILABLE")
            elif fields.get("contact") == "0":
                self.emit("NO CONTACT — place finger on sensor")
            elif fields.get("contact") == "1" and self.last in (
                    "SENSOR UNAVAILABLE", "NO CONTACT — place finger on sensor"):
                # Contact alone does not prove the detector has a learned baseline.
                self.emit("WAITING FOR READY — keep light contact")


def run_view(serial_factory, port, *, baud=115200, duration=None,
             output=None, messages=None, clock=time.monotonic):
    output = sys.stdout if output is None else output
    messages = sys.stderr if messages is None else messages
    display = PressDisplay(output)
    connection = None
    opened = False
    code = 0
    try:
        options = dict(port=None, baudrate=baud, timeout=.2)
        if os.name == "posix":
            options["exclusive"] = True
        connection = serial_factory(**options)
        connection.dtr = connection.rts = False
        connection.port = port
        connection.open()
        opened = True
        print("Press test view; nothing is saved. Ctrl+C to exit.", file=messages, flush=True)
        display.emit("WAITING FOR DETECTOR STATUS")
        started = clock()
        next_request = started
        attempts = 0
        while duration is None or clock() - started < duration:
            if not display.acknowledged and clock() >= next_request:
                if attempts >= 3:
                    raise RuntimeError("No press-reset acknowledgement; check firmware in make console")
                # A fresh baseline makes READY visible even if it was emitted
                # before this viewer opened. Retry only until reset is acknowledged.
                connection.write(b"debug on\npress-reset\n")
                connection.flush()
                attempts += 1
                next_request = clock() + 2
            data = connection.read(min(4096, connection.in_waiting or 1))
            if data:
                display.feed(data)
    except KeyboardInterrupt:
        pass
    except Exception as error:
        print(f"Press view error: {error}\nClose other serial monitors and check the port.", file=messages)
        code = 2
    finally:
        if connection is not None:
            if opened:
                try:
                    connection.write(b"debug off\n")
                    connection.flush()
                except Exception as error:
                    print(f"Could not restore compact output: {error}", file=messages)
            try:
                connection.close()
            except Exception as error:
                print(f"Could not close serial port: {error}", file=messages)
                code = 2
    return code


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--duration", type=float)
    args = parser.parse_args(argv)
    if not args.port or args.baud <= 0:
        parser.error("a nonempty port and positive baud are required")
    if args.duration is not None and (not math.isfinite(args.duration) or args.duration <= 0):
        parser.error("duration must be positive and finite")
    import serial
    return run_view(serial.Serial, args.port, baud=args.baud, duration=args.duration)


if __name__ == "__main__":
    raise SystemExit(main())
