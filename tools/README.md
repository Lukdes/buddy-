# Optional serial viewer and text recorder

This laptop app listens to the output already printed by Buddy's firmware. It
does not upload firmware, call the C++ programs, change sensor settings, or parse
and smooth readings. Firmware is built and uploaded separately from this app.

Close the PlatformIO Serial Monitor first with Ctrl+C. Only one application can
own a serial port at a time. Run these commands from the Buddy Minus folder.

## Current two-way glove workflow

For a physical pressing test in both directions with no port arguments:

```sh
make test-sos
```

Connect both gloves with antennas and close other serial viewers first. This
command discovers exactly two supported CP210x/CH340 USB bridges, verifies one
Feather and one Lite using firmware node IDs, enables both buzzers and displays
labelled READY/press, buddy receipt, manual ACK and buzzer states. Wait for READY
on the sensor you touch, then press and release; test the other glove in the
same session. Oxygen alarms are labelled separately. The current gesture fires
at confirmed onset, not after a five-second hold.

Ctrl+C attempts to silence both, checks output status and closes the ports.
Read any silence-confirmation failure instead of assuming buzzing stopped.
Reset can enable output again. This command never uploads, records or injects
simulated values. It refuses ambiguous devices, unidentified firmware and locked
silent profiles. Restore normal combined firmware explicitly if necessary.
`DURATION=<seconds>` optionally bounds the live observation after setup.

For the copyable setup/upload/enable/view/silence sequence, start with
[Activating the working SOS system](../OPERATIONS.md#quick-start-activate-the-working-two-way-sos-system).
Firmware runs autonomously after power-up. `make enable-alerts PORT=...` restores
runtime buzzer output without uploading; `make press-view` does not enable it.

Combined normal and bench firmware now use the original BPM calculator by default.
The added HR quality gate no longer hides otherwise valid original estimates.
Contact, library-validity and 30–220 BPM bounds still apply; invalid readings stay
`--`. Radio, buzzer and oxygen SOS remain active. Boot output identifies the HR
mode, and `debug on` status includes `hr_mode=original`. This is not an accuracy
claim. The isolated `test-original-heart-rate` command remains sensor-only; use
combined uploads for communication and alerts.

Manual optical SOS now fires on confirmed **press onset**. Wait for
`PRESS event=ready`, then make one brief press and release; no two-second hold or
plateau is required. A three-sample causal median plus two consecutive qualifying
samples provides a short noise check. A clean step fires 80 ms after its first
changed sample in host tests; radio delivery adds scheduling/airtime/retry delay.
One event is allowed per release cycle, including across reset/contact loss.

Startup movement remains in learning until independent variation bounds and an
extra 500 ms confirmation pass. `baseline_state` explains why it is waiting.
This guards manual SOS only; HR/SpO2 acquisition continues. `make view` displays
messages; `make console` accepts `press-reset`, `debug on`, etc. `hold-reset` and
`tap-reset` remain aliases. Reset cannot bypass observed release or cancel a sent
SOS. Silent profiles keep buzzers locked off.

For a quiet press-only test, close the current serial console with Ctrl+C, then:

```sh
make press-view PORT=<feather-port>
```

It shows only learning/readiness, press, release and contact/unavailable states:

```text
LEARNING — keep light contact
READY — no press detected
PRESS DETECTED — SOS requested
RELEASE DETECTED — wait for READY
```

This laptop-only view sends `debug on` and `press-reset` to start a fresh detector
baseline, filters the display, and restores `debug off` on exit. It never records,
uploads firmware, sends SOS commands or changes buzzer enablement. It does not
accept typed firmware commands; use Ctrl+C and `make console` for those. Optional
`DURATION=<seconds>` bounds the view. Press detection is the firmware's report,
not proof of intentional pressure or buddy delivery; the false-positive issue is
unchanged. Use the full console for diagnostics and `make record` for an explicit
unaltered serial capture.

Original BPM/SpO2 math and oxygen SOS are unchanged. This is still an experimental
signal-change detector: movement/release can resemble pressing, and weak gradual
changes may be missed. Fast confirmation does not establish reliable intent
recognition. See [GLOVE.md](GLOVE.md) for checks and remaining physical validation.

For unattended software work, `make test-pipeline` runs both actual glove
applications against synthetic estimates and a fake half-duplex transport.
It never opens hardware ports or flashes boards. `make radio-model MODEL_DISTANCE=10`
shows illustrative air/water propagation calculations, not measured distance.
See [PIPELINE_TESTING.md](PIPELINE_TESTING.md) for coverage, assumptions and sources.

Bench and silent builds accept `radio-check` in `make console PORT=...`. This
read-only audit compares repeated radio version/mode/configuration reads at
8 MHz and 1 MHz, using both CS/transaction orderings. It does not modify radio
settings. `debug on` also emits these audits on initialization/TX failures.
Version should be `12`; all-zero reads mean local radio access is failing,
not a confirmed RF packet-delivery or distance problem. The audit cannot identify
which wire, power rail, module or host input is at fault. Keep buzzer testing
separate; compile-time silent profiles prevent output even after a reset.

The Feather and Lite are both sensor sources and alert receivers. Use board
names for combined LoRa firmware; `upload-sender` and `upload-receiver` below
remain the older ESP-NOW workflow.

```sh
# Setup and nearby calibration (both radios need antennas)
make setup
make ports
make calibrate PORT=<one-glove-port>

# All functions on either board, or both boards together
make upload-all-feather PORT=<feather-port>
make upload-all-lite PORT=<lite-port>
make upload-all FEATHER_PORT=<feather-port> LITE_PORT=<lite-port>

# Isolated interactive tests; each replaces firmware on the selected board
make test-sensor BOARD=feather1 PORT=<feather-port>
make test-radio BOARD=lite PORT=<lite-port>
make test-buzzer BOARD=lite PORT=<lite-port>

# Full interactive two-board test, opening the Feather console afterward
make test-all FEATHER_PORT=<feather-port> LITE_PORT=<lite-port>

# Display only / interactive commands / explicit recording
make view PORT=<glove-port>
make press-view PORT=<glove-port>
make console PORT=<glove-port>
make silence PORT=<glove-port>
make enable-alerts PORT=<glove-port>
make record PORT=<glove-port> NAME=contact_check
```

`make` shows the segregated sections. `uv` automatically uses its usual
`~/.local/bin/uv` installation when available; `UV=/path/to/uv` still overrides it.
Upload-all means one combined sensor/radio/buzzer program, not successive component
images. Restore combined operation with upload-all after isolated tests.
`BOARD` must be explicitly `feather1` or `lite` for isolated tests. Radio-only
firmware must be installed on the other board too for a matching text exchange.
The buzzer-only image starts OFF: type `test` for a bounded six-second buzz,
`pattern` for two short pulses repeated three times, or `stop` to stop immediately.
For an isolated comparison with the added HR quality filter bypassed, run
`make test-original-heart-rate BOARD=feather1 PORT=<port>` (or `BOARD=lite`).
This uploads `glove_<board>_sensor_original_hr` and opens the interactive console.
`make upload-original-heart-rate BOARD=... PORT=...` uploads without opening it;
use `make view PORT=...` afterward for read-only output. Radio and buzzer stay off.
The original Maxim BPM candidate still needs contact, library validity and the
30–220 BPM range check; missing values remain unavailable. Sensor settings,
SpO2 calculation and raw samples are unchanged. This is a comparison mode, not
an accuracy fix. Restore `upload-all-feather` / `upload-all-lite` for full operation.

`test-heart-rate` and `test-spo2` are aliases of `test-sensor`: both estimates use
the same matched optical samples. Hardware tests require user observations and
input; running a target does not automatically establish a pass.

Normal live output has only these fields:

```text
HR: 65 bpm | SpO2: 100.0% | SOS: OFF
HR: 65 bpm | SpO2: 97.0% | SOS: ON (low oxygen)
HR: 65 bpm | SpO2: 100.0% | SOS: ON (manual)
```

`--` means unavailable or stale, never a substituted value. SOS includes local
and received buddy causes; manual and low-oxygen states can both be shown.
A failed manual delivery adds `[delivery unconfirmed]` within the SOS field.
Sensor-unavailable, lost-link, radio-error and delivery-failure conditions are
silent. Link/radio faults appear as `[link lost]` / `[radio unavailable]` in the
SOS field; debug output retains details. Calibrated separation still uses two
short buzzes repeated three times. It can sound while SOS is OFF; the three-long
fault pattern has been removed.

In `make console`, type `sos`, `cancel`, `alerts off`, `alerts on`, `debug on`,
`debug off`, `calibrate`, or `calibrate-limit` and press Enter. `make view` remains
read-only and does not forward typed commands. `debug on` restores full radio,
validity, calibration and buzzer details and shows the latest retained error;
`debug off` restores the compact display. Explicit `raw on` retains raw samples.
Sensor settings, estimates and the packet contract are unchanged by the display
simplification. Bench synthetic output is labelled `[SYNTHETIC]`.

`make silence` and `make enable-alerts` send commands and check the device state;
they need a free port and do not flash firmware or record. Silence lasts until
`alerts on` or a reset. Compile-time silent and sensor-only builds cannot enable
buzzing through `alerts on`. Full normal firmware must be uploaded to restore
that capability. Closing a viewer does not silence a running normal profile.
See [GLOVE.md](GLOVE.md) for pins, timing and current verification limits.

### Sensor/reference diagnostic check

`make calibrate-radio` (and its older `calibrate` alias) calibrates LoRa link
quality. It does not calibrate HR or SpO2. For a sensor comparison, first use the
sensor-only image, stop the other viewer with Ctrl+C, and run:

```sh
make check-sensor PORT=<sensor-port> REFERENCE_HR=<watch-bpm> DURATION=60
```

Use `REFERENCE_SPO2=<reference-percent>` for a separate oxygen comparison, when
available. References may be measured before/after the window if simultaneous
measurement is unavailable; this limits the comparison to approximate agreement.
The diagnostic requires radio-off/output-locked firmware, inspects raw samples
in memory, and prints only the compact live measurements followed by a summary.
It preserves outliers and unavailable values. No recording is saved and no
calibration correction is fitted. The raw pair rate uses approximate FIFO times,
not a hardware acquisition clock or proof of physiological accuracy. Raw output
and debug mode are disabled on exit. Reference agreement at rest does not validate
accuracy during contact changes or across low-oxygen levels.
The diagnostic now also summarizes original library HR candidates and the subset
accepted by the glove's independent pulse-periodicity gate. Rejected candidates
remain visible in that summary and in raw/debug diagnostics. More `--` readings
may mean unreliable windows were rejected, not that measurement accuracy has
been established. The gate does not use the supplied reference to alter BPM.
At the end, a per-window table shows each candidate, pulse-implied BPM,
correlation, RMS and the explicit firmware decision reason. These details are
kept only in memory until printed; old runs with summary-only output cannot be
reconstructed into individual raw waveforms or per-window reasons.

## Shortcuts with uv

With `uv` installed, these commands automatically prepare the Python environment:

```sh
make view
make record
make record NAME=contact_test_001 SOURCE=sender
make record NAME=contact_test_002 DURATION=60 NOTES="Finger contact experiment"
make ports
```

Both modes display the board's existing output. Only `make record` saves files.
Use `PORT=/dev/cu.YOUR_BOARD_PORT` if automatic port selection is unsuitable.
`SOURCE` is a metadata label, not a firmware selector. Press Ctrl+C to finish.
`make` alone lists the commands. `make setup` explicitly installs the locked
dependencies; `make test` runs the existing transport and file-integrity checks.
The environment lives in the ignored `.venv/`; dependency versions are recorded
in `pyproject.toml` and `uv.lock`.

You can also run the app directly through uv:

```sh
uv run python tools/record.py
uv run python tools/record.py --record contact_test_001 --source sender
```

## Firmware upload shortcuts

For the combined two-way LoRa gloves, see [GLOVE.md](GLOVE.md). Use
`make upload-glove-lite PORT=...` or `make upload-glove-feather1 PORT=...` for
those board-specific profiles, and `make test-glove` for host checks. The
`upload-radio*` targets below retain the standalone text-message tests.

Close the serial monitor or recorder before uploading. Connect the intended
board by USB, then run `make ports` to identify its port. With similar boards,
connect one at a time to establish which port belongs to which board.

```sh
make upload-sender PORT=/dev/cu.YOUR_SENDER_PORT
make upload-receiver PORT=/dev/cu.YOUR_RECEIVER_PORT
make upload-radio PORT=/dev/cu.YOUR_RADIO_PORT
make upload-radio-lite PORT=/dev/cu.YOUR_LITE_PORT
make upload-radio-feather1 PORT=/dev/cu.YOUR_FEATHER_PORT
```

Replace the example ports with the actual ports from `make ports`. Each command
builds the selected firmware and uploads it in one step. The sender is the board
physically wired to the sensor; the receiver is the separate board receiving
wireless packets. Uploading to the battery-powered sender requires connecting
its USB cable temporarily. These commands cannot update it through the receiver.

`make upload-radio` selects the standalone `lora_test` environment for an
Feather wired to an RFM96W using the CAD pins. `make upload-radio-lite`
selects `lora_test_lite` for Lite wiring (SCK18/MOSI23/MISO19/CS33/RST27/G0=25). See [LORA_TEST.md](LORA_TEST.md) for its wiring and
test procedure. `make upload-radio-feather1` selects the board 1 repair wiring
(SCK26/MOSI18/MISO19/CS33/RST27/G0=25). Each upload replaces the firmware running on that board.

Uploads require an explicit `PORT`. This prevents automatic port selection but
cannot verify the board's physical role: selecting the wrong port still uploads
the wrong firmware. `SOURCE` is only a recording label and does not affect uploads.
Viewing and recording remain separate commands and never trigger an upload.

The Makefile uses PlatformIO's usual `~/.platformio/penv/bin/pio` installation
when present, otherwise `pio` from PATH. Override the executable if needed:

```sh
make upload-sender PORT=/dev/cu.YOUR_SENDER_PORT PIO=/path/to/pio
```

After a successful upload, run `make view PORT=...` or `make record PORT=...`
using that board's port. No source edits or GitHub download are performed by
these commands; they upload the firmware built from the current local checkout.

For the two-board arrangement, the sensor stays on the sender and the vibration
module moves to the observer's receiver. With power disconnected, connect module
IN to receiver GPIO27, VCC to receiver 3V (as in the previously tested setup), and
GND to receiver GND. Confirm the module supports that supply; do not power a bare
motor from GPIO. Remove the motor connection from the sender.
Upload both updated firmwares to their respective boards: `make upload-sender
PORT=<sender-port>` removes sender alerts; `make upload-receiver
PORT=<receiver-port>` enables receiver alerts. Then view/record the receiver.
No physical rewiring or upload is performed by editing/building this project.

## Direct commands using PlatformIO's Python

List devices:

```sh
~/.platformio/penv/bin/python tools/record.py --list-ports
```

View only, without saving:

```sh
~/.platformio/penv/bin/python tools/record.py --port /dev/cu.YOUR_BOARD_PORT
```

View and record:

```sh
~/.platformio/penv/bin/python tools/record.py --port /dev/cu.YOUR_BOARD_PORT --record contact_test_001 --source sender
```

Use your device's actual port. `--source` is an optional user-supplied label for
the firmware already running; it does not select or flash firmware. It can be
`sender`, `receiver` or `heartrate`. Sender and receiver print BPM/SpO₂; heartrate
prints BPM only. The recorder saves whatever that board prints, including
unavailable readings, startup messages and errors. It cannot recover raw red/IR
waveforms or measurements that the firmware does not print.

Press Ctrl+C to stop. Add `--duration 60` to stop automatically after one minute.
You can omit `--port` when exactly one USB serial device is connected. The default
baud rate is 115200. Bare `--record` uses the name `capture`. Each recording gets a
unique folder and never overwrites another recording:

```text
data/raw_records/contact_test_001_<UTC timestamp>_<unique suffix>/
  serial.txt
  metadata.json
```

`serial.txt` contains exactly the bytes received from USB, with no timestamps or
headers inserted. It is a text log for the firmware's current ASCII output.
Metadata separately records laptop start/stop UTC, port, baud, source label,
notes, byte count, SHA-256 and completion status. Start/stop times are not optical
acquisition timestamps. Readings retain the sensor/estimator limitations of the
existing firmware; recording does not improve their accuracy.

Text is flushed to disk after every received chunk. On normal stop the file is
synced and metadata finalized. Disconnects leave an `incomplete` capture and do
not reconnect silently. A capture with no received bytes is marked `empty`. If
the process or laptop crashes, metadata may remain `recording`; treat that as an
unfinished capture. No guarantee is made against hardware power-loss data loss.

The app sends no serial commands and does not deliberately pulse reset lines.
Opening a serial port can nevertheless reset some boards. Recording begins after
the app connects, so earlier terminal output is not included.

All recordings are in the ignored `data/` folder. Keep a separate backup. In
view-only mode no recording folder or files are created. You may use PlatformIO's
ordinary monitor instead whenever recording is unnecessary.

## Continuous receiver alarm

The receiver keeps GPIO27 HIGH while fresh, valid SpO2 is **strictly below 98%**.
At or above 98% turns it OFF. There is no pulse timeout, cooldown, or re-arm latch.
Invalid data, lost contact, or no accepted packet for more than two seconds turns
it OFF. When valid low readings return it turns ON again immediately.

`src/vibration.cpp` receives the latest wireless SpO2, validity/contact state,
and callback arrival timestamp from the receiver loop. It runs inside receiver
firmware and checks freshness even when packets stop. Packet age is not sensor
acquisition age: the existing packet has no acquisition timestamp. The five-second
connection-loss serial warning remains; no separate loss-of-link vibration pattern
is implemented. Loss of packets turns the oxygen alarm off after two seconds.
Upload with `make upload-receiver PORT=<receiver-port>`.

In `src/vibration.cpp`, `initialSpO2Threshold` controls the default threshold,
`vibrationPin` is set to GPIO 27, and `vibrationActiveHigh` is set to true. These
settings passed a bench test on the current module: GPIO 27 HIGH drove vibration
and LOW stopped it, confirmed by the user. The user reports VCC wired to 3V and
shared ground; full electrical specifications have not been independently verified.
Recheck wiring when changing hardware. No motor power should come directly from
a GPIO.

For later on-device algorithm integration, call
`vibration::setThreshold(percent)` from the receiver loop context (include
`Vibration.h`). It rejects
nonfinite values and values outside (0, 100], leaving the previous setting intact.
The threshold takes effect on the next loop update. A host-to-device command
protocol is not implemented. The policy lives in `include/SpO2Alert.h`. Its standalone default is 100%;
receiver initialization overrides it with `initialSpO2Threshold` (98%).

Receiver USB output records the motor state and threshold.
SpO2 display uses nine significant digits to avoid rounding a below-threshold
value such as 99.9 to 100. Startup identifies this diagnostic as continuous-v2.
The wireless packet format and underlying sensor estimation are unchanged. Sender GPIO27 stays LOW.

Run `make test-alert` with a host C++ compiler installed to test synthetic readings
and timing without touching hardware. If macOS reports an SDK/linker architecture
mismatch, select an installed SDK compatible with the compiler through `SDKROOT`
for that command; this is a host-toolchain issue, not a firmware upload failure.
Tests include threshold boundaries, sustained
low readings, recovery/contact return, invalid inputs, threshold changes, and
millisecond timer rollover. Do not induce desaturation to test an alert. Physical
motor ON/OFF operation passed; precise physical timing, startup behavior under
different power conditions, and vibration interference with optical sensing need
further verification. This is an experimental alert, not a validated
safety alarm. Upload the receiver using the explicit port workflow above.

For a standalone motor bench test, the `vibration_test` environment uses labelled
synthetic 96% input, waits ten seconds after boot, and supplies valid input for five seconds before invalidating it to end the
pulse on GPIO 27. It reads no sensor and sends no radio packets. Each reset
(including one caused by opening a monitor) starts a new test. It replaces the
receiver firmware until normal receiver firmware is uploaded again:

```sh
pio run -e vibration_test -t upload --upload-port <receiver-port>
make view PORT=<receiver-port>
# After the test, stop the monitor and restore wireless receiver operation:
make upload-receiver PORT=<receiver-port>
```

## Sender sampling check

The sender reads matched red/IR samples from the FIFO and reports its processed
sample-pair rate in USB output, for example:

```text
Sample pairs/s=25.0 (expected 25; 25 pairs/1000 ms)
```

The rate includes pairs collected without finger contact. It measures processing
throughput over the reporting interval, not signal quality or individual sample
timing, and does not prove that no samples were lost. Small interval fluctuations
can occur; a persistently incorrect rate needs investigation because the BPM
algorithm assumes 25 sample pairs per second.

To upload this change, connect USB to the board physically wired to the sensor
and use `make upload-sender PORT=<sender-port>`. Leave the separate receiver
running receiver firmware. After upload, record from the sender's USB port:

```sh
make record NAME=sampling_check SOURCE=sender DURATION=60
```

Use `PORT=<sender-port>` when multiple USB devices are connected. `SOURCE` only
labels the capture. The sample-rate diagnostic is not transmitted to the receiver;
it requires the sender's USB connection. Compare resting BPM with the reference
device during the capture. Physiological accuracy still requires validation.

The Python bundled with PlatformIO already includes pyserial. The uv environment
gets pyserial from `pyproject.toml`. Run the transport/persistence tests with
`make test`, or with PlatformIO's Python:

```sh
~/.platformio/penv/bin/python -m unittest discover -s test -p 'test_*.py' -v
```

## Standalone radio test

See [LORA_TEST.md](LORA_TEST.md) for the isolated RFM96W LoRa test,
current wiring, build/upload commands, sending typed messages with Enter, and
interpreting serial output.

## Presentation demo: manual SOS and synthetic oxygen

Use the separate demo images on **both** gloves; normal `upload-all` and existing
bench workflows retain their original behavior. Close viewers before any upload.

```sh
make build-demo
make upload-demo FEATHER_PORT=<identified-feather-port> LITE_PORT=<identified-lite-port>
```

The demo boots in **manual mode**: real HR/SpO2 estimates are displayed, and
confirmed physical press onset triggers the usual bidirectional six-second SOS.
Live oxygen alarms are off by default and can now be enabled explicitly with
the Live status Low-oxygen SOS toggle. Separation
reminders are also muted so the sound has one clear cause. It is a presentation
configuration, not the full monitoring configuration.

For a physical manual demonstration, `make test-sos` can monitor both boards and
enable output, with confirmed-silence cleanup. It does not upload firmware.
For oxygen simulation, close that monitor and open `make console PORT=...` for
each board in separate terminals. Type these commands **inside the serial
consoles**, not the shell:

1. On both boards: `debug on`, `alerts on`, then `demo oxygen`.
2. Immediately on the selected source only: `demo run`.
3. Observe the labelled 30-second script: 99% for 4 seconds, 97% for 20 seconds,
   then 98% for 6 seconds. The existing two-estimate confirmation/recovery rule
   and six-on/ten-rest buddy buzzing remain unchanged. Manual presses, optional
   button input and serial `sos` are suppressed during oxygen mode.
4. Both boards automatically leave oxygen mode 30 seconds after their own mode
   command and return to manual mode. The receiver must be armed immediately
   before starting the source; a delayed setup requires rearming it. Either board
   can be the source. Re-arm both before reversing direction.

Receiver oxygen mode accepts only fresh **synthetic** low status newer than its
mode entry. Its local live measurements cannot cause oxygen alerts. `demo run`
replaces only the source's displayed/transmitted test reading with an explicitly
labelled synthetic oxygen value; HR is unavailable during that synthetic segment,
and real sensor processing continues independently. There is no invented normal
value for a missing real reading. Simulation entry disables live oxygen alerts and keeps them off when resuming
real estimates. Enable the live oxygen toggle explicitly afterward if desired. Arbitrary `sim ...` inputs are refused in demo images.

`demo manual` clears the local demo alarm/queue state and returns to live manual
mode. To stop everything, send `stop` on **both** consoles; one board's command
is not a remote emergency stop. `stop` exits simulation, clears local alarm state
and disables buzzer output. Exiting a console alone does not silence firmware.
Reset restores manual mode with runtime alerts enabled. Restore full monitoring
later with `make upload-all ...`.

### Local presentation status interface

The demo emits one `DEMO_STATUS key=value ...` line per second even when debug is
off. It includes node ID, mode, local reading source (`live` / `synthetic`), script
phase, local oxygen-detector state (0 unknown / 1 normal / 2 low), accepted buddy
low status and the two alert-enable flags. The compact HR/SpO2 line remains.
`local_oxygen_state` describes the estimator policy, **not** whether an alarm is
enabled; a live low value can be visible while its SOS toggle is off.
`source` describes the local reading, not a remote alarm's origin.

The local server owns each serial port once, checks both node IDs and
`DEMO_STATUS` support before enabling, coordinates the two mode commands, and
streams these fields to the browser. With `debug on`, existing `PRESS`,
`SOS_REQUEST`, `TX`, `ACK`, `BUDDY_ESTIMATE` (including `SYNTHETIC`) and `BUZZER`
lines supply detector/delivery/output events. Show manual and synthetic oxygen
sources separately. ACK confirms packet receipt, not audible hardware behavior.
The local server is described below; viewing still saves no recordings.

## Local HTML presentation interface

Start from the repository root after installing dependencies with `make setup`:

```sh
make demo-ui
```

Open <http://127.0.0.1:8765>. The server binds only to loopback, uses the existing
pyserial dependency and needs no external services, browser USB permission or
extra web packages. It neither uploads firmware nor saves recordings. Install the
`_demo` profiles on **both** boards first using `make upload-demo ...` above.
Close other serial viewers before selecting **Connect gloves**. The controller
finds exactly two supported USB bridges and verifies the Feather/Lite firmware
identities, explicit demo status, radio initialization and unlocked output before
permitting a demo. Connection starts with both outputs muted.

- **Manual SOS** is a switch that enables physical pressing in both directions, showing the
  detector's learning/READY/press states, real valid HR/SpO2, delivery ACK and buddy
  buzzer output separately. This uses confirmed press onset, not a five-second
  timer. The independent **Low-oxygen SOS** switch enables real oxygen alarms
  in both directions. Both switches may be on together, or either may be off.
  UI state is confirmed on both gloves rather than assumed after a click.
- **Start simulation** in the separate Simulation section selects Feather → Lite
  or Lite → Feather, coordinates both
  demo modes and runs the labelled 30-second 99/97/98% sequence. Manual triggers
  are suppressed while oxygen mode is active. At completion the controller
  stops both outputs and reports whether the receiver actually confirmed low
  **and** recovery in the matching phases; timeout alone is not a success. Select
  Manual SOS again to enable a physical demonstration afterward. Missing or stale estimates show
  unavailable rather than a plausible value; simulated oxygen is visibly marked.
- **Stop both** sends stop to both and checks `alerts_enabled=0` and `buzzer=0`
  before reporting confirmed silence. **Disconnect safely** does this and closes
  the serial handles. A failed confirmation is an error, not a successful stop.

If the browser stops polling for about eight seconds, the bridge requests stop
on both. This is a fallback, not a substitute for the Stop control. Ctrl+C in the
server terminal also attempts confirmed silence and closes ports. A disconnect,
reset or lost telemetry disables the live presentation and attempts cleanup;
inspect any **silence NOT confirmed** warning. Power cycling the demo firmware
returns to manual mode with alerts enabled. Only one controller may own a port.
The last 200 events exist only in memory and clear when the server restarts.

Direct command (or to choose a different HTTP port):
`uv run python tools/demo_server.py --port 8765`.
The interface source is `tools/web/`; the serial/HTTP controller is
`tools/demo_server.py`. `DEMO_STATUS` now carries explicit fresh heart/oxygen
validity flags, so the browser never infers validity from a numeric value alone.

The page presents **Live status** first, with Feather/Lite sensor readings and
current device output. The separate **Simulation** section contains the synthetic
SpO2 readout, phase sequence, direction and test result. Synthetic values are never
returned as the live `bpm`/`spo2` fields: the API provides `live_fresh` and a separate
`simulation_spo2` field. The current firmware does not report the source's real
estimates while injecting a synthetic reading, so that source's live readings
show unavailable during simulation rather than retaining stale data. Its radio
and buzzer status remain live. Detailed events are in a collapsed Activity panel.

### Two-glove simulation panels and two-direction test

Simulation now has separate **Feather** and **Lite** panels. Each shows its own
synthetic test input, the synthetic oxygen value received over the radio from its
buddy, and its current buzzer output. A receiver is not shown as generating a
local test value. Received values expire after three seconds and stay separate
from live HR/SpO2. No missing value is inferred from the other board's display.

**Test selected direction** runs the selected source once. **Test both directions**
runs Feather → Lite, confirms stop, then Lite → Feather, about 30 seconds per
source plus setup. This is a sequential two-way radio demonstration, not two
simultaneous injected alarms. Each source panel retains its own sent-low and
received-recovery result, so one direction cannot make the other appear passed.
Stop/disconnect cancels the pending reverse run; browser inactivity also prevents
starting it. No firmware upload or packet/estimator change is needed for this UI
update. Software tests cover progression, separate results, received-value expiry
and cancel/inactivity behavior; fresh physical verification of the automatic
sequence is still pending.

### Independent live SOS switches

Live status has **Manual SOS** and **Low-oxygen SOS** switches. They configure both
nodes and independently gate local event transmission and buddy buzzer causes.
The low-oxygen rule is unchanged: two fresh valid readings below 98% confirm low;
two at/above 98% confirm recovery. Missing/stale data cannot become an alarm or
recovery. HR validity is independent. Real estimates continue with both off.
Both policies are checked through `DEMO_STATUS`, and buzzer enablement is checked
through `STATUS`; a failed confirmation reports an error and attempts stop.

The UI needs `live_controls=1` demo firmware on both nodes. Serial equivalents
inside a console are `live manual on/off` and `live oxygen on/off`; these change
the selected node only. UI controls apply to both and stop existing alarms before
changing policy. `stop` mutes all outputs; the browser switches show effective
output-enabled policies, not an unconfirmed desired setting. Simulation pauses
live causes and clears the live oxygen policy so timeout cannot re-enable it.
The normal/bench profiles and estimation/packet algorithms remain unchanged.
