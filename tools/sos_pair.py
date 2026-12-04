#!/usr/bin/env python3
"""Monitor physical pressing SOS in both directions; no uploads or recordings."""
import argparse
import math
import os
import sys
import time

from press_view import PressDisplay

USB_BRIDGES = {(0x10C4, 0xEA60), (0x1A86, 0x7523), (0x1A86, 0x55D4)}
NAMES = {1: "Feather", 2: "Lite"}


def discover(ports):
    candidates = sorted({p.device for p in ports if (p.vid, p.pid) in USB_BRIDGES})
    if len(candidates) != 2:
        raise RuntimeError("Connect exactly two glove USB bridges (CP210x/CH340), "
                           "disconnect extra matching adapters, then retry. Use make ports to inspect.")
    return candidates


def fields(line):
    return dict(part.split("=", 1) for part in line.split() if "=" in part)


class LabelledOutput:
    def __init__(self, label, output):
        self.label, self.output, self.pending = label, output, ""

    def write(self, text):
        self.pending += text
        while "\n" in self.pending:
            row, self.pending = self.pending.split("\n", 1)
            print(f"[{self.label}] {row}", file=self.output, flush=True)
        return len(text)

    def flush(self):
        self.output.flush()


class Board:
    def __init__(self, connection, port):
        self.connection, self.port = connection, port
        self.pending, self.discarding = bytearray(), False
        self.node, self.status, self.display = None, {}, None
        self.manual_sequences, self.sound = set(), None
        self.last_error = None

    def send(self, command):
        self.connection.write((command + "\n").encode())
        self.connection.flush()

    def lines(self):
        data = self.connection.read(min(4096, self.connection.in_waiting or 1))
        self.pending.extend(data)
        rows = []
        while b"\n" in self.pending:
            row, _, rest = self.pending.partition(b"\n")
            self.pending = bytearray(rest)
            if not self.discarding and len(row) <= 8192:
                rows.append(row.decode(errors="replace").strip())
            self.discarding = False
        if len(self.pending) > 8192:
            self.pending.clear()
            self.discarding = True
        return rows

    def observe(self, row, *, live=False, output=None):
        f = fields(row)
        if row.startswith("STATUS "):
            try:
                node = int(f.get("node", "0"))
            except ValueError:
                node = 0
            if node not in NAMES or (self.node is not None and node != self.node):
                raise RuntimeError(f"{self.port}: unexpected glove identity")
            self.node, self.status = node, f
        if not live:
            return
        name = NAMES[self.node]
        if row.startswith("GLOVE v1 "):
            raise RuntimeError(f"{name} reset during the test; restarting is required")
        if row.startswith("STATUS ") and (f.get("output_locked") != "0" or
                                         f.get("alerts_enabled") != "1"):
            raise RuntimeError(f"{name}: audible output is no longer enabled")
        self.display.line(row)
        if row.startswith("TX type=2 "):
            self.manual_sequences.add(f.get("seq"))
        elif row.startswith("ACK ") and f.get("seq") in self.manual_sequences:
            print(f"[{name}] SOS DELIVERY ACKNOWLEDGED", file=output, flush=True)
            self.manual_sequences.discard(f.get("seq"))
        elif row.startswith("BUDDY_SOS event="):
            print(f"[{name}] RECEIVED SOS from {NAMES[3-self.node]} "
                  f"(event {f.get('event')})", file=output, flush=True)
        elif row.startswith("BUZZER ON "):
            self.sound = f.get("reason")
            if self.sound in ("6", "7"):
                kind = "MANUAL SOS" if self.sound == "7" else "OXYGEN SOS"
                print(f"[{name}] {kind} BUZZER ON", file=output, flush=True)
        elif row.startswith("BUZZER OFF "):
            if self.sound in ("6", "7"):
                print(f"[{name}] BUZZER OFF", file=output, flush=True)
            self.sound = None
        elif row.startswith("ERROR") and row != self.last_error:
            print(f"[{name}] {row}", file=output, flush=True)
            self.last_error = row


def run_pair(serial_factory, ports, *, duration=None, output=None, messages=None,
             clock=time.monotonic, sleep=time.sleep):
    output = output or sys.stdout
    messages = messages or sys.stderr
    boards, enabled, code = [], False, 0

    def poll(live=False):
        for board in boards:
            for row in board.lines():
                board.observe(row, live=live, output=output)
        sleep(.01)

    try:
        if len(ports) != 2 or len(set(ports)) != 2:
            raise RuntimeError("Exactly two distinct glove ports are required")
        for port in ports:
            connection = serial_factory(port=None, baudrate=115200, timeout=.05,
                                        **({"exclusive": True} if os.name == "posix" else {}))
            board = Board(connection, port)
            boards.append(board)
            connection.dtr = connection.rts = False
            connection.port = port
            connection.open()
        print("Finding both gloves by firmware node ID; close other viewers. "
              "No upload, simulation or recording.", file=output, flush=True)
        deadline, next_query = clock() + 12, 0
        while clock() < deadline and not all(b.node for b in boards):
            if clock() >= next_query:
                for board in boards:
                    board.send("debug on\nstatus")
                next_query = clock() + 2
            poll()
        if {b.node for b in boards} != {1, 2}:
            raise RuntimeError("Could not identify one Feather and one Lite from firmware STATUS")
        for board in boards:
            if board.status.get("output_locked") != "0":
                raise RuntimeError(f"{NAMES[board.node]} has silent/test firmware. "
                                   "Restore normal combined firmware first.")
            if board.status.get("radio") != "1":
                raise RuntimeError(f"{NAMES[board.node]} radio is not initialized")
            print(f"[{NAMES[board.node]}] {board.port}", file=output, flush=True)
            board.display = PressDisplay(LabelledOutput(NAMES[board.node], output))
        print("Enabling both buzzers. Keep antennas attached. Wait for READY on the "
              "sensor you touch, then press and release. Either direction works. "
              "Ctrl+C silences both and exits.", file=output, flush=True)
        enabled = True  # Cleanup must run even if a write/confirmation fails.
        for board in boards:
            board.status = {}
            board.send("alerts on\npress-reset\nstatus")
        deadline, next_query = clock() + 8, clock() + 2
        while clock() < deadline and not all(b.status.get("alerts_enabled") == "1" for b in boards):
            if clock() >= next_query:
                for board in boards:
                    board.send("alerts on\npress-reset\nstatus")
                next_query = clock() + 2
            poll()
        if not all(b.status.get("alerts_enabled") == "1" and
                   b.status.get("output_locked") == "0" for b in boards):
            raise RuntimeError("Both buzzer enablements were not confirmed")
        # Fresh detector acknowledgements make READY visible after the handshake.
        for board in boards:
            board.send("press-reset")
        started = clock()
        while duration is None or clock() - started < duration:
            poll(live=True)
    except KeyboardInterrupt:
        pass
    except Exception as error:
        print(f"Two-glove test error: {error}", file=messages, flush=True)
        code = 2
    finally:
        identified = [b for b in boards if b.node in NAMES]
        if enabled:
            for board in identified:
                board.status = {}
                try:
                    board.send("alerts off\nstatus")
                except Exception as error:
                    print(f"Could not silence {NAMES[board.node]}: {error}", file=messages)
            deadline = clock() + 3
            try:
                while clock() < deadline and not all(
                    b.status.get("alerts_enabled") == "0" and b.status.get("buzzer") == "0"
                    for b in identified
                ):
                    poll()
            except Exception as error:
                print(f"Silence confirmation failed: {error}", file=messages)
            if len(identified) == 2 and all(b.status.get("alerts_enabled") == "0" and
                                          b.status.get("buzzer") == "0" for b in identified):
                print("Both buzzers OFF (confirmed).", file=output, flush=True)
            else:
                print("Silence NOT confirmed on both boards. Close viewers, then use "
                      "make silence PORT=... or disconnect power if still buzzing.", file=messages)
                code = 2
        closed = True
        for board in boards:
            try:
                if board.node in NAMES:
                    board.send("debug off")
            except Exception:
                pass
            try:
                board.connection.close()
            except Exception as error:
                print(f"Could not close {board.port}: {error}", file=messages)
                closed = False
                code = 2
        print(("Test stopped; serial handles closed. " if closed else
               "Test stopped; serial handle cleanup failed. ") + "Firmware remains powered; "
              "reset can enable buzzers again.", file=output, flush=True)
    return code


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--duration", type=float)
    args = parser.parse_args(argv)
    if args.duration is not None and (not math.isfinite(args.duration) or args.duration <= 0):
        parser.error("duration must be positive and finite")
    import serial
    from serial.tools import list_ports
    try:
        ports = discover(list_ports.comports())
    except RuntimeError as error:
        print(str(error), file=sys.stderr)
        return 2
    return run_pair(serial.Serial, ports, duration=args.duration)


if __name__ == "__main__":
    raise SystemExit(main())
