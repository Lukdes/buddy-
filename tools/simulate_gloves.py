#!/usr/bin/env python3
"""Host-only two-glove pipeline verification. No hardware, recording or flashing.

Compiles the actual glove.cpp twice, with separate state/clocks and fake sensors,
GPIO and SPI. Transfers its encoded packets over a deterministic half-duplex
channel with 103 ms packet airtime. All physiological/channel values are SYNTHETIC.
"""
import argparse
import json
import math
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
AIRTIME_MS = 103
STEP_MS = 10


class Node:
    def __init__(self, executable, clock):
        self.process = subprocess.Popen([str(executable), str(clock)], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, text=True, bufsize=1)
        self.state = self.request("state")

    def request(self, command):
        self.process.stdin.write(command + "\n")
        self.process.stdin.flush()
        line = self.process.stdout.readline()
        if not line:
            raise RuntimeError("Simulator node exited during " + command)
        self.state = json.loads(line)
        return self.state

    def close(self):
        self.process.stdin.close()
        try:
            self.process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        self.process.stdout.close()
        if self.process.returncode:
            raise RuntimeError("Simulator node failed: " + str(self.process.returncode))


class Pair:
    def __init__(self, binaries, clocks=(5000, 200000)):
        self.nodes = [Node(binary, clock) for binary, clock in zip(binaries, clocks)]
        self.now = 0
        self.flights = []
        self.history = [[], []]
        self.logs = [[], []]
        self.rssi = -60
        self.snr = 8
        self.blocked = False
        self.drop = lambda source, frame: False
        self.duplicate = False
        self.duplicates = []
        self.counts = dict(sent=0, delivered=0, collision=0, dropped=0, duplicate=0)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        for node in self.nodes:
            node.close()

    def exchange(self, index, request):
        state = self.nodes[index].request(request)
        for line in state["log"].splitlines():
            self.logs[index].append((state["time_ms"], line))
        for frame in state["frames"]:
            frame.update(source=index, end_ms=frame["start_ms"] + AIRTIME_MS, handled=False)
            self.flights.append(frame)
            self.counts["sent"] += 1
        return state

    def command(self, index, text):
        self.exchange(index, "command " + text)

    def run(self, duration):
        if duration % STEP_MS:
            raise ValueError("duration must align with the synthetic 10 ms clock")
        for _ in range(duration // STEP_MS):
            # All starts in the prior tick are known before delivering its frames.
            for frame in self.flights:
                if frame["handled"] or frame["end_ms"] > self.now:
                    continue
                frame["handled"] = True
                other = 1 - frame["source"]
                collision = any(f["source"] == other and
                                f["start_ms"] < frame["end_ms"] and
                                frame["start_ms"] < f["end_ms"] for f in self.flights)
                if collision or self.nodes[other].state["transmitting"]:
                    self.counts["collision"] += 1
                elif self.blocked or self.drop(frame["source"], bytes.fromhex(frame["hex"])):
                    self.counts["dropped"] += 1
                else:
                    self.exchange(other, f"receive {self.rssi} {self.snr} {frame['hex']}")
                    self.counts["delivered"] += 1
                    if self.duplicate and bytes.fromhex(frame["hex"])[5] != 4:
                        self.duplicates.append((self.now + 300, other, frame["hex"]))
            remaining = []
            for at, destination, payload in self.duplicates:
                if at > self.now or self.nodes[destination].state["transmitting"]:
                    remaining.append((at, destination, payload))
                else:
                    self.exchange(destination, f"receive {self.rssi} {self.snr} {payload}")
                    self.counts["duplicate"] += 1
            self.duplicates = remaining
            for index in range(2):
                state = self.exchange(index, f"step {STEP_MS}")
                self.history[index].append({key: value for key, value in state.items()
                                            if key not in ("frames", "log")})
            self.now += STEP_MS

    def assert_that(self, condition, message):
        if not condition:
            raise AssertionError(message + " at simulated t=" + str(self.now) + " ms")

    def summary(self, name):
        return dict(scenario=name, synthetic=True, duration_ms=self.now,
                    channel=dict(self.counts),
                    radio_errors=sum("RADIO_TX_IRQ_TIMEOUT" in line for log in self.logs for _, line in log))


def oxygen_cycle(binaries, origin):
    with Pair(binaries) as pair:
        recipient = 1 - origin
        pair.command(0, "sim 99"); pair.command(1, "sim 99"); pair.run(5000)
        pair.assert_that(all(n.state["oxygen_state"] == 1 for n in pair.nodes), "healthy baseline")
        pair.command(origin, "sim 97"); pair.run(300)
        pair.assert_that(not pair.nodes[recipient].state["peer_low"], "one low estimate must not trigger")
        start = pair.now
        pair.run(22000)
        low_rows = [r for r in pair.history[recipient] if r["time_ms"] >= start and r["peer_low"]]
        pair.assert_that(any(r["buzzer"] and r["sound"] == 6 for r in low_rows), "remote oxygen buzzer")
        pair.assert_that(any(not r["buzzer"] and r["sound"] == 6 for r in low_rows), "remote oxygen rest")
        first_low = low_rows[0]["time_ms"]
        pair.assert_that(all(not r["buzzer"] for r in low_rows
                             if 6100 < (r["time_ms"] - first_low) % 16000 < 15900),
                         "freshness gaps must not restart the same event's buzz during its rest")
        pair.command(origin, "sim 98"); pair.run(5000)
        pair.assert_that(pair.nodes[origin].state["oxygen_state"] == 1, "two-estimate recovery")
        pair.assert_that(not pair.nodes[recipient].state["peer_low"] and
                         not pair.nodes[recipient].state["buzzer"], "remote recovery stops alarm")
        pair.assert_that(any("ACK seq=" in line for _, line in pair.logs[origin]), "real firmware ACK handling")
        pair.command(origin, "sim off"); pair.run(3000)
        pair.assert_that(pair.nodes[origin].state["oxygen_state"] == 0, "unavailable is unknown")
        return pair.summary("oxygen_" + ("feather_to_lite" if origin == 0 else "lite_to_feather"))


def manual_retry(binaries):
    with Pair(binaries) as pair:
        pair.run(4000)
        # Lose the first manual frame, then duplicate delivered event frames.
        lost = []
        def drop_first_manual(source, frame):
            if source == 0 and frame[5] == 2 and not lost:
                lost.append(True)
                return True
            return False
        pair.drop = drop_first_manual; pair.duplicate = True
        pair.command(0, "sos"); start = pair.now; pair.run(9000)
        rows = [r for r in pair.history[1] if r["time_ms"] >= start and r["sound"] == 7]
        pair.assert_that(lost and rows and any(r["buzzer"] for r in rows), "retry delivers manual SOS")
        pair.assert_that(not pair.nodes[1].state["buzzer"], "manual alarm expires despite duplicates")
        pair.assert_that(rows[-1]["time_ms"] - rows[0]["time_ms"] <= 6010, "duplicates cannot extend manual timer")
        pair.assert_that(any("ACK seq=" in line for _, line in pair.logs[0]), "retry acknowledged")
        pair.command(0, "sos"); pair.run(2000); pair.command(0, "cancel"); pair.run(2500)
        pair.assert_that(pair.nodes[1].state["sound"] != 7, "manual cancellation delivered")
        pair.run(2000)  # Existing six-second local duplicate-trigger guard.
        pair.command(1, "drop-acks on"); pair.command(0, "sos"); pair.run(10000)
        pair.assert_that(pair.nodes[0].state["delivery_unconfirmed"], "bounded retries report missing ACK")
        pair.assert_that(not pair.nodes[1].state["buzzer"], "ACK failure cannot keep remote alarm on")
        return pair.summary("manual_loss_duplicates_cancel_ack_failure")


def simultaneous_and_dropout(binaries):
    with Pair(binaries, clocks=(0xfffff000, 900000)) as pair:
        pair.command(0, "sim 97"); pair.command(1, "sim 97"); pair.run(7000)
        pair.assert_that(all(n.state["peer_low"] for n in pair.nodes), "simultaneous two-way low events across clock rollover")
        pair.command(0, "sos"); pair.command(0, "sim 98"); pair.run(3000)
        pair.assert_that(pair.nodes[1].state["sound"] == 7, "manual survives oxygen recovery")
        pair.command(0, "sim invalid"); pair.command(1, "sim invalid"); pair.run(4000)
        pair.assert_that(all(n.state["oxygen_state"] == 0 and not n.state["peer_fresh"] for n in pair.nodes),
                         "missing data stays unknown, not recovery")
        pair.blocked = True; pair.run(7000)
        pair.assert_that(all(n.state["peer_lost"] and not n.state["buzzer"] for n in pair.nodes),
                         "link loss is visible and silent")
        pair.blocked = False; pair.run(5000)
        pair.assert_that(all(not n.state["peer_lost"] for n in pair.nodes), "link reconnects")
        return pair.summary("simultaneous_rollover_invalid_link_loss_reconnect")


def separation(binaries):
    with Pair(binaries) as pair:
        # Forward channel model only: distance is simulator ground truth, never
        # inferred by firmware. Assumed -60 dBm at 1 m, path-loss exponent 2.
        pair.rssi = -60
        pair.run(35000)
        pair.assert_that(all(n.state["calibrated"] and not n.state["weak"] for n in pair.nodes),
                         "synthetic nearby calibration")
        pair.rssi = round(-60 - 20 * math.log10(20))
        start = pair.now; pair.run(15000)
        pair.assert_that(all(n.state["weak"] for n in pair.nodes), "synthetic weak link enters reminder")
        for history in pair.history:
            rows = [r for r in history if r["time_ms"] >= start and r["sound"] == 4]
            pulses = sum(r["buzzer"] and (i == 0 or not rows[i - 1]["buzzer"]) for i, r in enumerate(rows))
            pair.assert_that(pulses == 6, "two short pulses repeated three times")
        pair.rssi = -60; pair.run(12000)
        pair.assert_that(all(not n.state["weak"] and not n.state["buzzer"] for n in pair.nodes),
                         "nearby recovery clears reminder")
        summary = pair.summary("synthetic_separation_1m_20m_1m")
        summary["distance_is_simulated_ground_truth"] = True
        return summary


def button_fallback(binaries):
    with Pair(binaries) as pair:
        pair.run(4000)
        pair.exchange(1, "button 1"); start = pair.now
        pair.run(1800)
        pair.assert_that(not any(r["sound"] == 7 for r in pair.history[0]
                                 if r["time_ms"] >= start), "short button hold must not trigger")
        pair.run(5000)  # Allow bounded radio retries after the two-second hold.
        pair.assert_that(any(r["buzzer"] and r["sound"] == 7 for r in pair.history[0]
                             if r["time_ms"] >= start), "debounced Lite button delivers remote SOS")
        pair.exchange(1, "button 0"); pair.run(7000)
        requests = [line for _, line in pair.logs[1] if "SOS_REQUEST source=button-hold" in line]
        pair.assert_that(len(requests) == 1 and not pair.nodes[0].state["buzzer"],
                         "held button creates one bounded manual event")
        return pair.summary("lite_button_fallback_to_feather")


def build_nodes(directory):
    compiler = shlex.split(os.environ.get("CXX", "c++"))
    env = os.environ.copy()
    mac_sdk = "/Library/Developer/CommandLineTools/SDKs/MacOSX15.4.sdk"
    if sys.platform == "darwin" and "SDKROOT" not in env and Path(mac_sdk).exists():
        env["SDKROOT"] = mac_sdk
    binaries = []
    for name, flag in [("feather", "BUDDY_GLOVE_FEATHER1"), ("lite", "BUDDY_GLOVE_LITE")]:
        binary = Path(directory) / name
        subprocess.run(compiler + ["-std=c++11", "-Wall", "-Wextra", "-Werror", "-D" + flag,
                                  "-Itest/glove_fakes", "-Iinclude", "test/glove_pipeline_node.cpp", "-o", str(binary)],
                       cwd=ROOT, env=env, check=True)
        binaries.append(binary)
    return binaries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scenario", choices=["all", "oxygen", "manual", "dropout", "separation", "button"], default="all")
    args = parser.parse_args()
    summaries = []
    with tempfile.TemporaryDirectory(prefix="buddy-pipeline-") as directory:
        binaries = build_nodes(directory)
        if args.scenario in ("all", "oxygen"):
            summaries += [oxygen_cycle(binaries, origin) for origin in range(2)]
        if args.scenario in ("all", "manual"):
            summaries.append(manual_retry(binaries))
        if args.scenario in ("all", "dropout"):
            summaries.append(simultaneous_and_dropout(binaries))
        if args.scenario in ("all", "separation"):
            summaries.append(separation(binaries))
        if args.scenario in ("all", "button"):
            summaries.append(button_fallback(binaries))
    print(json.dumps(dict(result="PASS", synthetic=True, hardware_test=False, scenarios=summaries), indent=2))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (AssertionError, RuntimeError, subprocess.SubprocessError, OSError) as exc:
        print("SYNTHETIC PIPELINE FAILED: " + str(exc), file=sys.stderr)
        raise SystemExit(1)
