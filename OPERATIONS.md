# Buddy Minus code handoff

Last updated: 2026-12-04. Read `AGENTS.md` before working. This handoff describes
source and the last verified hardware state, not the state of currently attached
USB devices. `CHANGELOG.md` retains the development history.

## Current outcome

Combined LoRa gloves on the repaired Feather board 1 and ESP32 Lite support
sensor acquisition, bidirectional oxygen SOS and optical manual SOS. Both gloves
have the same role: sense, send, receive and buzz. Original ESP-NOW sender,
receiver and standalone heart-rate firmware remain separate entry points.

- Coordinated pressing tests succeeded Feather-to-Lite and Lite-to-Feather.
  Logs showed matching manual events, buddy buzzer output, acknowledgements,
  release and return to READY. The user confirmed audible responses both ways
  and the reverse buzzer stopping afterward.
- Earlier labelled synthetic 97% -> 98% hardware checks verified oxygen SOS and
  recovery in both directions, including the six-on/ten-rest policy and audible
  response. These establish pipeline behavior, not oxygen-estimation accuracy.
- Last agent-verified uploads (2026-12-04) were `glove_feather1_demo` and
  `glove_lite_demo`. Both runtime outputs were confirmed OFF after the synthetic
  demonstration checks, and the controller released both ports following a radio
  availability failure. Reset enables manual-mode alerts again. Compile-time
  silent profiles remain a different, persistent lock.

Latest operator feedback: the current demo worked, with inconsistent optical
contact still degrading readings. Treat stable placement/contact as a demo
requirement; sensing accuracy and motion robustness remain unvalidated. This
feedback does not establish that the earlier intermittent radio fault is fixed.

## Presentation demo and local HTML interface

Separate `_demo` profiles now default to physical manual SOS only while real
measurements stay visible. `make build-demo` builds both; `make upload-demo
FEATHER_PORT=... LITE_PORT=...` is the explicit upload. On both demo consoles,
`demo oxygen` arms a 30-second synthetic-only receiving interval; immediately
`demo run` on one source runs 99% (4 s), 97% (20 s), 98% (6 s), then returns to
manual mode. Both peers expire their own oxygen mode automatically. Synthetic
and live inputs remain isolated during simulation. Outside simulation,
independent Live status Manual SOS and Low-oxygen SOS toggles may enable either
or both real alarm causes on both gloves.
Send `stop` to both for a full local-output stop. Follow the complete procedure
in `tools/README.md`, including alerts enablement and mode timing.

`make demo-ui` starts the local HTML interface at `http://127.0.0.1:8765`.
Connect explicitly in the browser, then select the Manual SOS / Low-oxygen SOS
switches or start the synthetic oxygen sequence in the separate Simulation section. Feather/Lite cards
show live-only readings; synthetic input and results appear below. During source
injection, unreported real estimates remain unavailable. The controller checks
firmware node IDs, demo support, radio availability and output locks. Estimates preserve
unavailable/stale flags; detector, delivery and buzzer state are displayed
separately. Stop both and safe disconnect check output status. Browser inactivity
and server shutdown also attempt silence. No recordings are saved.

Live switches require `live_controls=1` demo firmware
and show confirmed effective state on both nodes. Entering simulation disables
live oxygen so timeout cannot re-arm it. Stop both mutes both switches.
Simulation has separate Feather/Lite panels for local
synthetic input, received buddy oxygen and buzzer output. Test both directions
runs Feather → Lite followed by Lite → Feather, with independent results and
stop before reversing. Stop/disconnect cancels the pending reverse leg. This
new automatic sequence has host checks; a fresh physical run remains pending.

The 2026-12-04 hardware checks through the HTML interface delivered synthetic low
oxygen and buddy buzzer output in both directions. Feather-to-Lite logs showed
recovery; Lite-to-Feather received recovery was not confirmed before the sequence
ended. Buzzer output had extra interruptions, and Feather later reported radio
unavailable. Reconnection was refused because radio initialization was unavailable;
cleanup confirmed both runtime alerts and GPIO outputs off, then released ports.
No fresh physical pressing or audible confirmation was performed. Do not report
this as a clean two-way recovery pass. The interface now explicitly distinguishes
received low/recovery from a sequence merely expiring, and reports radio faults.

Follow-up direct serial checks later showed both radios responding, including
16 successful Feather register probes and transmitted/received packets. The
latest demo images with independent live SOS controls were then uploaded to both
boards. Through the HTML interface, manual-only, oxygen-only, both-on and both-off
settings were confirmed on both real nodes. Both radios were online, and both
buzzers were confirmed off afterward. These are policy/control checks, not new
physical press, real low-oxygen detection or audible alarm validation. The radio
fault remains intermittent rather than established as permanently resolved.

Next: repeat synthetic recovery in both directions using the stricter result
check, then coordinate physical manual pressing with the user. Normal full monitoring can be restored later with
`make upload-all ...` if desired. The localhost server may remain running without
holding serial ports when connection is refused.

## Quick start: activate the working two-way SOS system

For an already flashed normal pair, the shortest physical test is `make test-sos`.
It finds the two supported USB bridges and checks actual firmware node identities
before enabling both buzzers. Both labelled sensor/press and delivery streams
remain visible, so either glove can be pressed in the same session. Wait for
READY, press and release. Ctrl+C requests silence, checks output status and
releases the ports; check any failure message. It never uploads or injects data.
Ambiguous ports, missing identities and compile-time silent profiles are refused.
Host fake-serial checks cover discovery, both identities/directions, busy ports,
silent/unknown firmware, failed enablement and cleanup. A fresh physical run of
this new laptop command is still pending; firmware is unchanged.

The combined firmware starts sensing and radio communication when the boards
power on. Make is the laptop interface for setup, uploads, viewing and output
controls; it does not need to remain running for the gloves to communicate.

### 1. Prepare and identify ports

Attach both 433 MHz antennas and close serial viewers. From the repository root:

```sh
make setup
make ports
```

Use the port listing and physical board identity to replace the two example
values below. Keep these assignments local to your terminal:

```sh
export FEATHER_PORT="/dev/cu.YOUR_FEATHER_PORT"
export LITE_PORT="/dev/cu.YOUR_LITE_PORT"
```

### 2. Upload normal combined firmware when needed

For new boards, changed firmware, or restoring after an isolated/silent test:

```sh
make upload-all FEATHER_PORT="$FEATHER_PORT" LITE_PORT="$LITE_PORT"
```

This uploads `glove_feather1` and `glove_lite`, not the legacy sender/receiver
images. Both normal profiles enable buzzer output after boot. Do not upload just
to open a viewer or re-enable a runtime-silenced board.

### 3. Enable alerts on firmware already installed

After a test has disabled runtime output, close the viewer and run:

```sh
make enable-alerts PORT="$FEATHER_PORT"
make enable-alerts PORT="$LITE_PORT"
```

Each command releases its port after checking the control response. These
commands do not flash firmware. They cannot unlock a compile-time `_silent`
profile; restore the normal combined firmware first in that case.

### 4. See pressing or type console commands

```sh
make press-view PORT="$FEATHER_PORT"
```

Keep light sensor contact, wait for `READY`, then press briefly and release.
`PRESS DETECTED` reports the local event; confirm the buddy buzz/ACK separately.
To reverse direction, exit with Ctrl+C and run the same command with
`PORT="$LITE_PORT"`. `press-view` is view-only and does not itself enable buzzers.

For compact HR/SpO2/SOS output use `make view PORT="$FEATHER_PORT"`. To type
commands use `make console PORT="$FEATHER_PORT"`, then enter `sos`, `cancel`,
`debug on`, `press-reset`, or `alerts off` **inside the serial console**, not in
the shell. `sim 97` / `sim 98` are bench-only commands and are not available in
normal profiles. Only one viewer/controller can own a board's port at a time.

### 5. Silence both boards after a test

Exit viewers with Ctrl+C before running:

```sh
make silence PORT="$FEATHER_PORT"
make silence PORT="$LITE_PORT"
```

Closing a viewer alone does not stop firmware or silence an alert. Runtime
silencing is lost on reset; use explicit silent profiles for persistent lockout.
These instructions describe an operator workflow, not a new hardware test.

## Architecture and source map

| Component | Role |
| --- | --- |
| `platformio.ini` | Board-specific normal, bench, silent and isolated-test builds; legacy profiles preserved. |
| `src/glove.cpp` | Nonblocking application scheduler, LoRa RX/TX, event/ACK delivery, console and buzzer output. |
| `src/glove_sensor.cpp` | Matched MAX30102 red/IR acquisition, original Maxim estimates, contact/dropout handling and optical press input. |
| `include/glove/Pins.h`, `Config.h` | Board wiring/identity and configurable timing/experimental threshold. |
| `include/glove/Protocol.h`, `Peer.h` | Versioned packet validation, identity/session/sequence/event handling, duplicates and stale data. |
| `include/glove/Delivery.h` | Prioritized pending messages, matching ACKs and bounded retries with jitter. |
| `include/glove/Alarm.h` | Oxygen confirmation and buddy alarm/feedback timing. |
| `include/glove/Input.h` | Stable-baseline learning, immediate press-onset confirmation, release latch and button fallback. |
| `include/glove/HeartQuality.h` | Additional HR diagnostics; rejection gate is opt-in, not normal firmware behavior. |
| `include/glove/LinkQuality.h` | Experimental nearby/boundary calibration and weak-link reminder. |
| `src/glove_buzzer_test.cpp`, `src/lora_test.cpp` | Separate isolated hardware tests that replace selected-board firmware. |
| `tools/record.py`, `press_view.py`, `glove_control.py`, `check_sensor.py` | Laptop viewing/recording, quiet press display, commands and coordinated sensor checks. |
| `tools/simulate_gloves.py`, `radio_model.py` | Labelled host pipeline simulation and propagation/timestamp research. |
| `test/`, `test/glove_fakes/` | Protocol, scheduler, sensor, input, buzzer, serial-tool and Make command checks. |

Full wiring and command details: `tools/GLOVE.md` and `tools/README.md`.
Synthetic test assumptions and sources: `tools/PIPELINE_TESTING.md`.

## Hardware and wiring

| Function | Repaired Feather board 1 | ESP32 Lite |
| --- | --- | --- |
| Node / buddy ID | 1 / 2 | 2 / 1 |
| Radio SCK | GPIO26 / A0 (repaired connection) | GPIO18 |
| Radio MOSI / MISO | GPIO18 / GPIO19 | GPIO23 / GPIO19 |
| Radio CS / reset / G0 | GPIO33 / GPIO27 / GPIO25 | GPIO33 / GPIO27 / GPIO25 |
| Sensor SDA / SCL | GPIO23 / GPIO22 | GPIO16 / GPIO17 |
| Active buzzer input | GPIO32 | GPIO32 |
| Optional SOS button | GPIO14 to ground, internal pull-up | GPIO14 to ground, internal pull-up |

Attach 433 MHz antennas before RF operation. Identify live USB ports with
`make ports`; port names do not identify firmware roles automatically. Close the
existing viewer normally; never kill an unknown recorder. Repaired Feather radio
wiring differs from the older standalone CAD profile.

## Runtime policies

### Measurements and oxygen SOS

The default HR output uses the original Maxim calculator, retaining contact,
library-validity and 30-220 BPM checks. Extra quality analysis is diagnostic-only
unless an explicit comparison build enables `BUDDY_GLOVE_HR_QUALITY_GATE`.
SpO2 calculation, HR calculation and manual-gesture learning are distinct paths.
Invalid/stale estimates remain unavailable. Sensor recovery retries do not block
radio/button processing.

The experimental threshold is 98%. Two consecutive fresh valid estimates below
it confirm low oxygen; two at or above it confirm recovery. HR validity does not
gate oxygen SOS. The buddy buzzes six seconds, rests ten and repeats while low
status is fresh. A stale interval silences the output without inventing recovery
or restarting the same event's cycle phase. Oxygen recovery does not cancel a
separate manual SOS. This fixed rule tests the delivery pipeline; no personalized
prediction model is integrated from the separate Buddy+ analysis project.

### Manual pressing SOS

Manual optical SOS uses confirmed onset, not tap counts or a timed hold. Stable
resting contact is learned with independent startup-quality checks. A causal
three-sample median detects a relative deviation of either polarity; a candidate
freezes the pre-press reference and the next supported sample confirms one SOS.
Release must be observed before rearming, including across resets/contact loss.
A received manual event requests one six-second buddy buzz. Duplicate packets do
not restart it. The optional GPIO14 debounced held-button fallback has host checks;
its physical wiring/operator validation remains separate.

`make press-view PORT=<port>` shows learning, READY, detected press and release
without physiology/radio clutter. It requests fresh learning but does not record
or enable alerts. Close any other port owner first. `make console PORT=<port>`
allows `debug on`, `press-reset`, `status`, `sos`, `cancel`, `alerts off/on`.
Normal output is compact HR/SpO2/SOS. Closing a viewer does not silence firmware.

### Radio and reminders

54-byte versioned packets carry IDs, sessions, sequences, event reasons, ages,
flags and checksum. ACKs/retries, duplicate suppression and session retirement
are handled in firmware. The DIO0 ISR only sets a flag; SPI runs in the main loop
rather than the installed LoRa library's callback ISR. Sender and receiver must
both run compatible combined profiles.

Sensor-unavailable, link-loss, radio-error and unconfirmed-delivery faults are
printout-only. The separate calibrated weak-link reminder uses two short pulses,
repeated three times, with cooldown. RSSI/SNR describes relative link quality;
uptime, RxDone and ACK timing do not measure distance or RF time-of-flight.

## Reproduce and operate

```sh
make setup
make ports
make test
make test-glove
make test-pipeline
make build-glove
make upload-all FEATHER_PORT=<feather-port> LITE_PORT=<lite-port>
make console PORT=<chosen-port>
make press-view PORT=<chosen-port>
```

For hardware-independent simulation, `make test-pipeline` requires a C++ compiler.
If macOS SDK linking fails, select an installed compatible SDK using `SDKROOT`;
see `tools/README.md`. `PIO=/path/to/pio` and `UV=/path/to/uv` override executable
selection without storing machine-specific paths in the project.

Synthetic console inputs such as `sim 97`, `sim 98`, `sim invalid`, `sim off`,
dropped ACKs and buzzer-load controls exist only in explicit `_bench` profiles.
Injection is labelled in output and packet flags; normal profiles reject synthetic
packets. `_silent` profiles inherit bench commands but compile GPIO32 locked LOW.
Sensor-only, radio-only and buzzer-only tests replace firmware: restore the desired
combined profile explicitly afterward. Do not induce desaturation to test alarms.

Viewing saves nothing. Recording is separate and explicit:
`make record PORT=<port> NAME=<name> SOURCE=<label> DURATION=60`.
Recordings preserve exact bytes and metadata under ignored `data/raw_records/`.

## Verification and remaining limitations

Current software check results for this push are recorded in `CHANGELOG.md`.
Hardware successes above were observed in earlier coordinated sessions; host
simulation and fresh builds are not new physical validation.

- Earlier light-contact changes caused false optical SOS events. Later successful
  deliberate presses establish function, not a measured false-positive rate.
  Keep manual recognition separate from unchanged physiological estimation.
- Feather has intermittently returned all-zero radio registers or timed out.
  Replugging through the same adapter restored operation in one investigation;
  adapter/power/contact/module cause remains unresolved. Retries can delay ACKs;
  no bounded hand-to-buddy latency or sustained delivery rate is established.
- Neither stable displayed SpO2 nor synthetic recovery validates physiological
  accuracy. Secure skin contact, motion robustness and synchronized reference
  evaluation remain necessary research work.
- The user reports pool communication across 25 m with both radios about 5 m
  underwater, and a dishwashing-glove water barrier. These are team-reported
  preliminary conditions, not an agent-run controlled range, depth, sealing or
  packet-loss validation. No waterproof rating is established.
- Physical distance-boundary calibration, underwater ranging and richer gesture
  input remain separate future work. No accurate metre conversion is implemented.

## Git and handoff

The authorized destination is Luke's `origin/main`; `fork` is the personal remote.
Check current remotes and fetch before future integration. Do not force-push.
Only commit/push when requested. Commit `2ac8638` published the tested combined
SOS firmware and handoff to `origin/main`. Local `main` now tracks `origin/main`.
Generated poster output/build assets, recordings, datasets, caches and local
configuration remain excluded. Keep the separate Buddy+ analysis folder separate.
