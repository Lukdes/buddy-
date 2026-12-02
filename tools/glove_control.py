#!/usr/bin/env python3
"""Send one explicit glove control command; never record or flash firmware."""
import argparse
import os
import sys
import time
import serial


def confirmed(command, line, started=False):
    if not line.startswith("STATUS "):
        return None
    fields = dict(part.split("=", 1) for part in line.split() if "=" in part)
    if command in ("alerts on", "alerts off"):
        wanted = "1" if command == "alerts on" else "0"
        return fields.get("alerts_enabled") == wanted and (
            command != "alerts on" or fields.get("output_locked") == "0")
    if started and fields.get("collecting") == "0":
        return fields.get("calibrated") == "1" and fields.get("cal_failed") == "0"
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--command", choices=["calibrate", "alerts on", "alerts off"], required=True)
    args = parser.parse_args()
    if not args.port:
        parser.error("an explicit nonempty port is required")
    connection = serial.Serial()
    connection.port = args.port
    connection.baudrate = 115200
    connection.timeout = .2
    if os.name != "nt":
        connection.exclusive = True
    connection.dtr = connection.rts = False
    try:
        connection.open()
        # Some bridges reset on open despite inactive control lines. Wait for setup.
        time.sleep(1.5)
        connection.reset_input_buffer()
        connection.write(("debug on\n" + args.command + "\n").encode())
        connection.flush()
        if args.command == "calibrate":
            print("Nearby calibration: keep both running gloves at a known nearby separation for 30 seconds.", flush=True)
        started = False
        deadline = time.monotonic() + (40 if args.command == "calibrate" else 5)
        while time.monotonic() < deadline:
            line = connection.readline().decode(errors="replace").strip()
            if line.startswith("CALIBRATION_NEAR "):
                started = True
            result = confirmed(args.command, line, started)
            if result is True:
                print("Calibration completed." if args.command == "calibrate" else args.command + ": confirmed.")
                return 0
            if result is False and args.command == "calibrate":
                print("Calibration failed; inspect debug output and the buddy link.", file=sys.stderr)
                return 1
        print("Command was not confirmed; no successful result is assumed.", file=sys.stderr)
        return 1
    except (serial.SerialException, OSError) as exc:
        print("Serial control failed: " + str(exc), file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("Control stopped.", file=sys.stderr)
        return 130
    finally:
        if connection.is_open:
            try:
                connection.write(b"debug off\n")
                connection.flush()
            except (serial.SerialException, OSError):
                pass
            connection.close()


if __name__ == "__main__":
    raise SystemExit(main())
