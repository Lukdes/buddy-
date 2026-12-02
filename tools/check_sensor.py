#!/usr/bin/env python3
"""Inspect live sensor data in memory; compare references without fitting readings."""
import argparse
import math
import os
import re
import statistics
import sys
import time
import serial

HR_LINE = re.compile(r"^HR: (\d+(?:\.\d+)?|--)(?: bpm)? \| SpO2: (\d+(?:\.\d+)?|--)%? \| SOS: (.+)$")
QUALITY_LINE = re.compile(r"^HR_QUALITY candidate_bpm=(-?\d+) library_valid=([01]) accepted=([01]) correlation=(-?\d+(?:\.\d+)?) period_samples=(\d+(?:\.\d+)?) rms=(\d+(?:\.\d+)?)(?: reason=(\w+))?$")
RAW_LINE = re.compile(r"^RAW fetched_ms=\d+ approximate_sample_ms=(\d+) red=(\d+) ir=(\d+)$")

class Frames:
    def __init__(self):
        self.pending = b""

    def feed(self, data):
        self.pending += data
        chunks = self.pending.split(b"\n")
        self.pending = chunks.pop()
        if len(self.pending) > 8192:
            raise ValueError("Serial line exceeded 8192 bytes; diagnostic stream is not usable")
        return [line.decode(errors="replace").strip() for line in chunks]

class Baseline:
    def __init__(self):
        self.hr = []
        self.spo2 = []
        self.raw_count = 0
        self.candidates = []
        self.accepted_candidates = []
        self.quality_rows = []
        self.first = self.last = None
        self.ir_range = None
        self.max_ir_step = 0
        self.previous_ir = None

    def accept(self, line):
        if "SYNTHETIC" in line:
            raise ValueError("Synthetic readings cannot establish sensor agreement")
        match = HR_LINE.fullmatch(line)
        if match:
            self.hr.append(None if match[1] == "--" else float(match[1]))
            self.spo2.append(None if match[2] == "--" else float(match[2]))
            return True
        match = QUALITY_LINE.fullmatch(line)
        if match:
            self.quality_rows.append({
                "candidate_bpm": int(match[1]), "library_valid": match[2] == "1",
                "accepted": match[3] == "1", "correlation": float(match[4]),
                "period_samples": float(match[5]), "rms": float(match[6]),
                "reason": match[7] or "unreported",
            })
            if match[2] == "1":
                self.candidates.append(float(match[1]))
                if match[3] == "1":
                    self.accepted_candidates.append(float(match[1]))
            return False
        match = RAW_LINE.fullmatch(line)
        if match:
            timestamp, red, infrared = map(int, match.groups())
            if self.first is None:
                self.first = timestamp
            self.last = timestamp
            self.raw_count += 1
            if self.ir_range is None:
                self.ir_range = (infrared, infrared)
            else:
                self.ir_range = (min(self.ir_range[0], infrared), max(self.ir_range[1], infrared))
            if self.previous_ir is not None:
                self.max_ir_step = max(self.max_ir_step, abs(infrared - self.previous_ir))
            self.previous_ir = infrared
        return False

    def approximate_rate(self):
        if self.raw_count < 2:
            return None
        span = (self.last - self.first) & 0xffffffff
        return (self.raw_count - 1) * 1000 / span if span else None


def describe(values, reference=None):
    valid = [x for x in values if x is not None]
    result = {"observations": len(values), "unavailable": len(values) - len(valid)}
    if valid:
        result.update(median=statistics.median(valid), low=min(valid), high=max(valid))
        if reference is not None:
            result["mean_abs_difference"] = statistics.mean(abs(x - reference) for x in valid)
    return result


def read_lines(connection, frames):
    return frames.feed(connection.read(max(1, min(connection.in_waiting, 4096))))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--duration", type=float, default=60)
    parser.add_argument("--reference-hr", type=float)
    parser.add_argument("--reference-spo2", type=float)
    args = parser.parse_args()
    if not args.port or not math.isfinite(args.duration) or args.duration <= 0:
        parser.error("a port and a positive finite duration are required")
    for value in (args.reference_hr, args.reference_spo2):
        if value is not None and (not math.isfinite(value) or value <= 0):
            parser.error("references must be positive finite values")
    if args.reference_spo2 is not None and args.reference_spo2 > 100:
        parser.error("reference SpO2 must not exceed 100")
    c = serial.Serial()
    c.port = args.port
    c.baudrate = 115200
    c.timeout = .1
    if os.name != "nt":
        c.exclusive = True
    c.dtr = c.rts = False
    frames, baseline = Frames(), Baseline()
    result = 0
    try:
        c.open()
        time.sleep(1.5) # Some bridges reset on open; wait for firmware setup.
        c.reset_input_buffer()
        c.write(b"debug on\nstatus\n")
        deadline, ready = time.monotonic() + 5, False
        while time.monotonic() < deadline and not ready:
            for line in read_lines(c, frames):
                if line.startswith("STATUS "):
                    fields = dict(p.split("=", 1) for p in line.split() if "=" in p)
                    ready = fields.get("output_locked") == "1" and fields.get("radio") == "0"
        if not ready:
            raise ValueError("Sensor-only firmware required. Close viewers, then upload-sensor BOARD=feather1|lite PORT=...")
        c.write(b"raw on\ndebug off\n")
        print("Sensor check: raw samples inspected in memory; no files saved. Keep steady light contact.", flush=True)
        deadline = time.monotonic() + args.duration
        while time.monotonic() < deadline:
            for line in read_lines(c, frames):
                if baseline.accept(line):
                    print(line, flush=True)
    except KeyboardInterrupt:
        print("Stopped; summary covers only received data.", flush=True)
        result = 130
    except (serial.SerialException, OSError, ValueError) as exc:
        print("Check incomplete: " + str(exc), file=sys.stderr)
        result = 1
    finally:
        if c.is_open:
            try:
                c.write(b"raw off\ndebug off\n")
                c.flush()
            except (serial.SerialException, OSError):
                pass
            c.close()
    for label, values, reference in [("HR", baseline.hr, args.reference_hr), ("SpO2", baseline.spo2, args.reference_spo2)]:
        print(label + " displayed-observation summary: " + str(describe(values, reference)))
    if baseline.quality_rows:
        print("Per-window HR decisions (no reference BPM is used by the gate):")
        print("window | candidate BPM | pulse-implied BPM | correlation | RMS | decision")
        for index, row in enumerate(baseline.quality_rows, 1):
            implied = f"{1500 / row['period_samples']:.1f}" if row["period_samples"] else "--"
            decision = ("ACCEPT " if row["accepted"] else "REJECT ") + row["reason"]
            print(f"{index} | {row['candidate_bpm']} | {implied} | {row['correlation']:.3f} | {row['rms']:.1f} | {decision}")
    if baseline.candidates:
        print("Original library candidate summary:", describe(baseline.candidates, args.reference_hr))
        print("Display-accepted candidate summary:", describe(baseline.accepted_candidates, args.reference_hr))
        print("Display-rejected candidates:", len(baseline.candidates) - len(baseline.accepted_candidates))
    print("Approximate raw pair rate:", baseline.approximate_rate(), "; IR range:", baseline.ir_range,
          "; largest adjacent IR step:", baseline.max_ir_step)
    print("Reference differences are descriptive, not synchronized accuracy validation or a calibration correction.")
    if not baseline.raw_count or not baseline.hr:
        print("No complete measurement stream received; no successful sensor check is assumed.", file=sys.stderr)
        result = result or 1
    elif not any(x is not None for x in baseline.hr + baseline.spo2) or any(
            reference is not None and not any(x is not None for x in values)
            for values, reference in [(baseline.hr, args.reference_hr), (baseline.spo2, args.reference_spo2)]):
        print("No valid estimates for the requested comparison; agreement cannot be assessed.", file=sys.stderr)
        result = result or 1
    return result

if __name__ == "__main__":
    raise SystemExit(main())
