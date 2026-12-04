# Combined two-way glove firmware

This experimental firmware connects the ESP32 Lite and repaired Feather board 1
through RFM96W LoRa. Each board reads its own MAX30102 and drives an active buzzer
on GPIO32 for buddy alerts. Predictions and personal calibration of physiological
thresholds are deferred. The bench SpO2 threshold is 98%.

The standalone sender, receiver, heart-rate, and radio-test environments remain
available. Each upload replaces the firmware on the selected board. The glove
protocol is separate from the existing ESP-NOW HeartPacket and radio text tests.

## Wiring and board identity

Disconnect USB and battery power before wiring. Attach a 433 MHz antenna to each
radio before running this firmware, which automatically sends heartbeats.

| Function | Repaired Feather board 1 | ESP32 Lite |
| --- | --- | --- |
| Node ID / expected buddy ID | 1 / 2 | 2 / 1 |
| Radio SCK | GPIO26 / A0 | GPIO18 |
| Radio MOSI | GPIO18 | GPIO23 |
| Radio MISO | GPIO19 | GPIO19 |
| Radio CS | GPIO33 | GPIO33 |
| Radio reset | GPIO27 | GPIO27 |
| Radio G0 / DIO0 | GPIO25 / A1 | GPIO25 |
| MAX30102 SDA | GPIO23 | GPIO16 |
| MAX30102 SCL | GPIO22 | GPIO17 |
| Active buzzer IN | GPIO32 | GPIO32 |
| SOS input to ground | GPIO14, internal pull-up | GPIO14, internal pull-up |
| Indicator LED | GPIO21 external, active HIGH | GPIO22 onboard, active LOW |

Use 3V3 and common ground for the radio and supported sensor/buzzer modules. Drive
the buzzer module's input with GPIO32, using the module's appropriate power supply.
The old receiver's GPIO27 vibration wiring conflicts with the radio reset pin.
These profiles use the bring-up notes' wiring, including the repaired Feather SCK
connection, rather than the original Feather CAD profile. Lite uses esp32dev as
its generic ESP32 build configuration. There is no automatic board-role detection.

## Board names and the sectioned Makefile

Both boards sense, send, receive and buzz. There are no permanent sender/receiver
roles in this LoRa pair. `make` prints separate sections for setup/calibration,
combined uploads, isolated hardware tests, viewing/controls, software checks and
legacy commands. Use `upload-all-feather`, `upload-all-lite`, or
`upload-all FEATHER_PORT=... LITE_PORT=...` for normal combined operation.
`test-all` uploads both normal profiles and opens an interactive Feather console;
it requires finger contact and explicit commands and does not claim an automatic
hardware pass. Sensor, radio and buzzer isolated commands are described in the
[workflow guide](README.md#current-two-way-glove-workflow).

## Build, test, and upload

```sh
make build-glove
make test-glove
make test
make ports
make upload-glove-lite PORT=<lite-port>
make upload-glove-feather1 PORT=<feather-port>
make view PORT=<board-port>
```

The standard PlatformIO executable override is `PIO=/path/to/pio`. Close viewers
and recorders before uploads. Press RESET after opening a viewer to see startup.
On macOS, if host C++ linking fails with the default SDK, select an installed
compatible SDK using SDKROOT as described in tools/README.md.

Direct build commands are `pio run -e glove_lite -e glove_feather1`. For upload,
add `-t upload --upload-port <actual-port>` and select exactly one environment.

## Agreed behavior and configurable defaults

- Feed only new, fresh, valid estimates into the oxygen decision. Two consecutive
  estimates below 98% establish a low event. Two at or above 98% clear it. A single
  value on either side retains the preceding confirmed state. Invalid readings
  enter Unknown and reset confirmation counts. Return from Unknown requires two
  valid estimates to establish Normal or Low again.
- A confirmed buddy low event sounds six seconds ON and ten seconds OFF,
  repeating while fresh low status is received. Confirmed recovery stops this
  cycle. Repeated status packets do not restart its timer. Loss of valid data
  stops using the old physiological estimate and gives an unavailable-data state
  shown in the printout, rather than treating missing data as recovery.
  A stale-data gap silences output while retaining this event's cycle phase;
  fresh data for the same event resumes that phase instead of restarting a buzz.
  A different event or changed peer session starts a new cycle.
- Three optical taps or a two-second GPIO14 button hold request manual SOS.
  The buddy sounds for six seconds once. A device ACK confirms packet receipt.
  Oxygen recovery does not cancel manual SOS. The originating board's `cancel`
  command sends an acknowledged cancellation for that manual event. Duplicate
  packets and cancellations arriving before their events cannot restart it.
- A new local manual trigger is ignored during the previous request's first six
  seconds. A held button emits once until released. Automatic oxygen and manual
  SOS have separate event identities and use the same transport and buzzer.
- Transport attempts are bounded to six with 500-899 ms retry gaps and initial
  jitter. Manual requests expire after ten seconds in the send queue. When device
  receipt cannot be confirmed, the origin reports DELIVERY_UNCONFIRMED in debug
  output and `[delivery unconfirmed]` in the compact SOS field; there is no fault buzz. Further user action can request a new event.
- New estimates are transmitted as they arrive. Otherwise heartbeats occur with
  1.1-1.7 second jitter. Estimate age travels with each status; receivers add local
  elapsed time plus a conservative 120 ms airtime allowance and stop using
  estimates older than two seconds. The allowance assumes the fixed 54-byte,
  SF7/BW125/CR4/5/CRC/preamble8 configuration (about 103 ms on air). The link timeout
  is five seconds after a valid, previously unseen packet, or ten seconds after
  startup if no buddy has ever been heard.

Routine estimate updates use 0-79 ms initial jitter on node 1 and 450-529 ms on
node 2. This reduces collisions from simultaneous one-second estimates; 80 ms
jitter alone was shorter than a packet's airtime. It is not synchronized time-slot
allocation and does not guarantee delivery. Manual SOS keeps its short initial
delay and retry priority.

Settings are in `include/glove/Config.h`. `OxygenDetector::setThreshold` is the
future model integration point and resets the confirmation state. The current
firmware does not accept a physiological threshold from a prediction model.

### Buzzer patterns

| Condition | Pattern | Priority / repeat |
| --- | --- | --- |
| Buddy manual SOS | Continuous six seconds | Highest; once per event |
| Buddy confirmed low oxygen | Six seconds ON, ten OFF | Until recovery or unavailable data |
| Local manual SOS requested | Two 50 ms pulses | Brief cue |
| Local manual SOS acknowledged | One 150 ms pulse | Brief cue |
| Link lost, radio error, unconfirmed delivery | Silent; printout only | Fault state retained |
| Calibrated weak link | Two 100 ms pulses, 100 ms internal gap, three pairs 800 ms apart | Repeat every 30 seconds |
| Local/buddy reading unavailable | Silent; HR/SpO2 unavailable in printout | Fault state retained |

Manual SOS takes precedence over the low-oxygen cycle. Local request/ACK cues
take precedence over the calibrated weak-link reminder. Lost links and radio
failures suppress that reminder rather than being interpreted as distance. Serial STATUS retains the underlying
conditions while only one buzzer pattern can play. The low cycle retains its
original phase if briefly overridden by a manual SOS. Pulse timing, reminder
cooldown, retry bounds, and the two-second button hold are configurable engineering
defaults for review, not validated human-factors or physiological settings.

## Sensor and optical manual pressing

The MAX30102 uses the sender's configuration: LED amplitude 60, averaging four,
red plus IR, sample rate 100, pulse width 411, ADC range 4096. The effective paired
rate is 25 Hz. The original Maxim SpO2/heart-rate algorithm runs on 100 matched
red/IR samples, retains 75, and recalculates after 25 new samples. Its HR candidate
must be in 30-220 BPM, and SpO2 in (0,100], with the library validity flags.

Normal combined firmware displays the original Maxim HR candidate after the
contact/library/range checks above. `HeartQuality.h` additionally analyzes
periodicity, repetition, RMS and candidate consistency, but this is diagnostic
by default. Only an explicit `BUDDY_GLOVE_HR_QUALITY_GATE` comparison build makes
its rejection gate affect HR availability. `HR_QUALITY` diagnostics retain the
candidate and decision reason; `check-sensor` can compare original and gated
candidates. These prototype checks do not establish accuracy. Watch/reference
readings are never algorithm inputs; HR mode does not change SpO2 or oxygen SOS.

FIFO reads check I2C transaction status and exact byte counts, and preserve
matched red/IR pairs. I2C failures, FIFO overflow, a backlog over 12 sample pairs
(480 ms), missing samples for 500 ms,
contact loss, and tap artifacts invalidate the estimation window. Sensor
initialization is retried every three seconds while radio and button SOS keep
running. Error messages are explicit. There is no invented estimate during warmup.
Conversions are paused while resetting the three FIFO pointers, then resumed.
This removed the observed immediate startup overflow on both bench sensors.

Manual optical SOS now triggers on **confirmed press onset**, not a timed hold
or tap count. After startup learning reports `PRESS event=ready`, each new sample
is processed immediately. A causal three-sample median rejects isolated spikes.
The first level outside the learned resting band freezes the reference; the next
qualifying sample confirms the same direction, with current raw input also still
displaced. One SOS is queued immediately on confirmation. There is no two-second
hold, plateau settling, or wait for a recording to finish.

At 25 pairs/s, a clean step is recognized 80 ms after its first changed sample in
host checks (median response plus one 40 ms confirmation interval). Sampling phase,
physical signal shape, transport scheduling, radio airtime and retries add latency;
this is not a guaranteed end-to-end delivery time. Manual packets retain their
existing priority over status packets, with the existing retry/ACK mechanism.

Startup learning is still separate and required. A rolling 50-sample window must
pass drift/transient checks, residual range <=4% of mean IR, raw span <=6%, and
500 ms of continuously acceptable centered windows. Unstable windows remain in
learning and are rejected rather than clamped into a usable band. The learned
onset margin is max(250 counts, 2.5 times residual range); it is a gesture boundary,
not an absolute physiological IR threshold. Quiet reference tracking stops as
soon as a candidate is seen. Two confirmations must occur within 160 ms; a sample
gap over 200 ms/contact loss cancels. A one- or two-sample glitch that has already
returned to rest cannot trigger through the delayed median.

One candidate/press per release cycle is allowed. Observed recovery at least 60%
toward the pre-press level (or into its release band) for 500 ms permits fresh
baseline learning. Reset/contact loss cannot bypass this latch. Use `press-reset`;
`hold-reset` and `tap-reset` remain aliases. These commands do not cancel an SOS
already sent. The GPIO button and typed `sos` fallback are unchanged.

Normal output includes `PRESS event=learning/ready/candidate/canceled/sos/released`
with confirmation count, onset elapsed time, baseline/level and learning quality
reason/range/span/drift. `PRESS event=sos` and `SOS_REQUEST source=press-onset`
show local recognition; matching `BUDDY_SOS` and event ACK show buddy delivery.
Silent profiles keep GPIO32 locked off regardless of SOS. Raw samples, sensor
settings, original BPM/SpO2 math, oxygen SOS policy and packet format are unchanged.
Existing artifact invalidation is invoked on a recognized onset; unavailable
physiological estimates stay unavailable.

This is an experimental abrupt-change detector, not validated pressure intent.
Movement, changed contact or release can resemble a press, and gradual weak
changes may still be absorbed as resting drift. Saved-data replay includes a
late event outside a planned press window, so fast confirmation alone is not
proof of correct recognition. Keep evaluation silent until labelled physical
press/no-press/release/movement tests establish acceptable behavior.

## Serial commands and data

For only human-readable manual-press states, use `make press-view PORT=...` after
closing other serial owners. This laptop tool starts a fresh baseline with
`debug on` / `press-reset`, hides measurements/radio diagnostics and shows
learning, ready, press detected, release, cancellation or unavailable/contact
states. It saves nothing and restores compact firmware output on exit. It does
not alter the detector, upload firmware or enable buzzers. A displayed press is
the detector's report; known false positives remain. Use the full console below
to send other commands or inspect delivery details.

Use a serial monitor capable of sending lines at 115200 baud. `make view` displays
output only; it does not forward keyboard input. Close it before opening an
interactive monitor:

```sh
pio device monitor -p <board-port> -b 115200 --filter send_on_enter
```

| Command | Action |
| --- | --- |
| `status` | Request the next report in the current display mode |
| `debug on` / `debug off` | Detailed diagnostics / compact HR, SpO2, SOS display |
| `alerts off` / `alerts on` | Disable/enable physical output until reset (except locked builds) |
| `stop` | Alias of `alerts off` |
| `sos` | Request a manual buddy SOS |
| `cancel` | Cancel the last locally requested manual SOS at the buddy |
| `raw on` / `raw off` | Enable/disable raw matched sample output |
| `press-reset` / `hold-reset` / `tap-reset` | Reset onset detection; release requirement remains |
| `calibrate` | Collect a nearby RSSI baseline for 30 seconds |
| `calibrate-limit` | Collect at a chosen separation boundary for 30 seconds |

The default live line contains only HR, SpO2 and SOS, preserving unavailable
values as `--`. SOS distinguishes manual and low-oxygen causes on either buddy;
failed manual delivery remains visibly unconfirmed. Press-onset events appear as
sparse additional event lines; other detailed output is opt-in.
The latest fault is retained and shown when debug is enabled.

In `debug on`, STATUS includes local validity, contact, peer freshness, link loss, delivery
confirmation, buzzer state, IRQ count, transmitted/received/rejected packet counts,
sequence gaps, calibration status and filtered RSSI/SNR. RX lines retain individual
RSSI/SNR and source uptime. Sequence gaps are diagnostics, not an exact RF loss
rate: locally queued/superseded packets can also leave sequence gaps. Unavailable
heart rate and SpO2 print as unavailable. Wire zero fields are interpreted only
together with validity flags. RAW lines contain fetch time, approximate FIFO sample
time, red and IR. Approximate time is reconstructed at 40 ms spacing and is not a
hardware acquisition timestamp. Enable explicit recording using the existing
`make record` flow when a permanent capture is wanted.

## Protocol and interrupt behavior

Each 54-byte little-endian packet contains magic BLG1, version 1, message type,
sender/recipient IDs, random boot session, packet sequence, event ID, ACK reference,
sender uptime, estimate age, raw IR, event age, scaled SpO2/BPM, validity/state flags,
reason, reserved bytes, and a CRC16-CCITT checksum. Radio payload CRC is also enabled.
Types are Status, Manual, CancelManual and Ack. Raw sender uptime is diagnostic;
the peers' clocks are not assumed synchronized. ACK elapsed time includes queueing,
airtime and retries. It measures an exchange, not radio propagation time.

The receiver verifies size, IDs, magic, version, type, checksum and numeric/flag
consistency before acting. Status changes are applied in sequence order. A 32-packet
receive window recognizes duplicates and limited reordering. A four-session retired
history rejects recent reboot replays. These checks are error filtering and pairing,
not encryption or authentication against a malicious transmitter. IDs are fixed to
this two-board pair. Multiple gloves need a separate pairing design.

DIO0's ISR sets a flag only. Main-loop work reads and clears IRQs, processes packet
bytes, and restores receive mode. Async TX maps DIO0 to TxDone, then restores RxDone.
The arduino-LoRa 0.8.0 built-in callbacks are deliberately unused because their ISR
reads SPI registers. A 500 ms TX IRQ watchdog reports missing completion and retries
radio initialization. Reception has no SPI polling fallback to conceal missing G0
interrupts. The cooperative loop still services the sensor and USB and does not
claim low-power sleep support.
Timeout diagnostics print the IRQ flags, operating mode and DIO level so
register-state failures are distinguished from successful alarm scheduling.
Bench/silent builds additionally support `radio-check`: repeated version/mode
and selected configuration reads at 8 MHz/1 MHz, with CS asserted before or after
the SPI transaction starts. This is read-only; it does not change RF settings.
With `debug on`, the same audit runs on initialization failure and TX timeout.
Version should remain 0x12. Mode without bit7 set indicates FSK/OOK rather than
LoRa if the SPI read is trustworthy; all-zero version/configuration reads instead
mean access itself is failing. Both need local interface/power investigation,
not merely a longer ACK timeout. These probes are not voltage measurements.

## Calibration and distance limits

Host-only pipeline scenarios and the air/water timing investigation are documented
in [PIPELINE_TESTING.md](PIPELINE_TESTING.md). Run `make test-pipeline` without
hardware and `make radio-model MODEL_DISTANCE=10` for illustrative physics.
Neither converts live uptime/ACK timestamps into distance.

Each boot automatically collects a nearby baseline for 30 seconds. Keep both
devices at a known nearby separation and representative antenna/body orientations.
At least ten valid packets are required. Calibration is volatile; repeat after a
reset, power change, or antenna/environment change. Start it again with `calibrate`.

The baseline is the median of up to 64 RSSI samples. Initially, the weak-link limit
is baseline minus 15 dB, an adjustable test heuristic. `calibrate-limit` replaces
that limit with measurements at the separation where reminders should start. It
requires a baseline and a median at least 3 dB weaker, otherwise it reports an
inconclusive limit. Failed recalibration remains visible through cal_failed or
limit_rejected. A failed near calibration leaves weak-link reminders disabled;
the link-loss timeout still operates.

RSSI/SNR are filtered for the link reminder only. Three successive filtered
observations below the limit or SNR below 0 dB enter Weak. Three observations at
least 3 dB above the limit and SNR >=2 dB clear it. Values in the intermediate band
retain the previous state. Raw RX measurements remain available for analysis.

This is a calibrated link-quality warning, not a distance sensor. Orientation,
body shielding, antenna placement and environment change RSSI independently of
distance. Timestamp freshness and ACK latency do not turn an SX127x into a precise
time-of-flight ranging radio. Semtech's separate SX1280 family includes a dedicated
ranging engine. Calibrate and measure known distances in the intended above-water
environment before selecting any practical warning boundary. The glove notes
report severe underwater attenuation; no underwater communication claim is made.

Primary sources consulted:

- [Semtech SX1276/77/78/79 datasheet, Rev. 7](https://cdn.sparkfun.com/assets/7/7/3/2/2/SX1276_Datasheet.pdf), IRQ mapping, RSSI/SNR and packet timing.
- [Semtech LoRa FAQ](https://www.semtech.com/design-support/faq/faq-lora/P20), path loss and link metrics.
- [Semtech wireless selector guide](https://www.semtech.com/uploads/common/SG-SEMTECH-WSP.pdf), SX1280 dedicated ranging capability.
- [arduino-LoRa 0.8.0 implementation](https://github.com/sandeepmistry/arduino-LoRa/blob/0.8.0/src/LoRa.cpp), IRQ callbacks and async TX behavior.

The datasheet also warns that strong-signal PacketRssi is nonlinear above -100 dBm.
The previously observed short-range desk values around -40 dBm should therefore
be treated as relative bench diagnostics, rather than a calibrated path-loss law.

## Bench verification without inducing desaturation

### Original BPM comparison

The user's selected default is now the original Maxim BPM in **all combined
normal/bench profiles**, with the added quality analysis diagnostic-only. Contact,
library validity and range bounds remain. Boot identifies the mode and debug
STATUS reports `hr_mode=original`; compact output is unchanged. The optional
`BUDDY_GLOVE_HR_QUALITY_GATE` build flag restores the additional gate only for an
explicit comparison, and conflicts with `BUDDY_GLOVE_ORIGINAL_HR`. No sensor
setting, SpO2 calculation, oxygen threshold or packet-format change accompanies
this selection. The isolated commands below remain available for quiet tests.

`make test-original-heart-rate BOARD=feather1 PORT=<port>` (or `BOARD=lite`)
uses a separate sensor-only image that displays the original Maxim BPM candidate
without the added IR-periodicity gate. Existing contact, library-validity and
30–220 BPM checks still apply. No replacement estimate or reference fitting is
performed. The gate metrics remain available in raw/debug diagnostics, with
`reason=original_hr_bypass` when the library candidate is accepted in this mode.
Radio never initializes and GPIO32 is locked LOW. Compare a ready-coordinated
steady-contact run against the watch; do not assume the earlier breadboard
accuracy transfers to the current mounting. Restore the normal combined profile
explicitly after the comparison.

### Synthetic oxygen and transport tests

The normal builds reject packets marked synthetic. Dedicated bench environments
enable explicit synthetic readings, dropped ACKs and muted transmit tests. Flash
both peers with bench builds for these tests:

```sh
make upload-glove-lite-bench PORT=<lite-port>
make upload-glove-feather1-bench PORT=<feather-port>
```

Open an interactive serial console on the board that will originate the test:

```sh
make console PORT=<originating-board-port>
```

Wait for `Terminal on ...`, then type `sim 97` and press Enter **inside that
console**. These are firmware commands, not shell commands: a prompt ending in
`%` or `$` means the console has closed. `make view` is read-only and cannot send
them. Two fresh simulated readings below 98% trigger the oxygen event; HR may
remain unavailable without blocking it. Use `sim 98` for confirmed recovery,
then `sim off` to restore actual sensor input. This tests threshold handling and
radio delivery, not SpO2 accuracy.

Ctrl+C closes the console but leaves firmware and alarm logic running. To stop
audible output, enter `alerts off` in the **buzzing board's** console; this runtime
setting lasts until `alerts on` or reset. Synthetic recovery should also be
confirmed at the buddy before concluding that the test cleared successfully.

Bench commands are `sim 97`, `sim 98`, `sim invalid`, `sim off`, `drop-acks on`,
`drop-acks off`, `mute on`, `mute off`, `buzzer on`, `buzzer off`. The buzzer switch
gates only physical GPIO output; radio, sensor and alarm logic continue running.
It permits matching traffic comparisons with the buzzer load enabled/disabled.
It is not present in normal firmware and does not stop the complete experiment.
Numeric synthetic input produces one fresh
estimate per second, is labelled SYNTHETIC in local and remote output, and does
not replace a real capture silently. It ignores optical gestures while active. Radios
still use the real transport. Return to normal builds after the bench exercise.

1. Verify both pin listings, RADIO_ONLINE, peer traffic and growing IRQ counts.
2. On one node, `sim 97`: after two estimates verify a buddy low event and six-second
   buzz followed by ten-second rest. Keep it low through one repeat. Repeat the
   exercise from the other node.
3. Send `sim 98` during the buddy buzz and confirm stopping after two fresh recovery
   estimates. Send `sim invalid` during a low cycle and verify Unknown/unavailable
   reporting without a technical-fault buzz.
4. Trigger `sos` at each node. Verify ACK at the sender and one six-second buddy
   buzz. Recovery of a simultaneous oxygen event must not cancel manual SOS.
5. Use `drop-acks on` at the recipient, trigger SOS, and verify retries, no buzzer
   restart on duplicates, and unconfirmed delivery at the sender. Restore ACKs.
6. Test `cancel` while the manual buzz is running. Repeated packets must not
   restart it. Check simultaneous requests in both directions.
7. Hold GPIO14's switch to ground for two seconds, release and repeat. Confirm one
   event per hold. Test brief presses, long presses (one SOS), release, normal motion and
   contact loss while recording raw output for later assessment.
8. After nearby calibration, measure at known increasing/decreasing separations,
   record raw RSSI/SNR, confirm reminder entry/recovery and cooldown. Compare body
   orientations. Use `mute on` to test lost-link indications, then restore transmit.
9. Disconnect/reconnect sensor power with board power off between wiring changes.
   Verify missing-sensor startup and later recovery without radio/SOS lockup.
10. Verify physical buzzer start/stop timing, input polarity, power stability and
    sensor interference. Serial GPIO decisions alone do not prove audible output.

Host checks exercise protocol corruption, identities, replay/duplicates, reordered
events and cancellation, timing/rollover, retries, invalid input, threshold recovery,
tap candidates, button debounce, calibration and the actual firmware scheduler with
mock GPIO/radio/sensor devices. They do not prove physiological accuracy, real tap
false-alarm rate, range, audible performance, waterproofing or underwater operation.

## Current verification and hardware handoff

See `../OPERATIONS.md` for the current concise handoff and `../CHANGELOG.md`
for fresh software checks. Last agent-verified uploads were the normal combined
Feather/Lite profiles. Directed optical pressing succeeded both ways with matching
buddy events, acknowledgements, release/rearm and user-confirmed audible output.
Earlier labelled synthetic oxygen SOS/recovery also passed both ways. Cleanup
left runtime alerts OFF and released the ports; reset enables alerts again.
False optical triggers and intermittent Feather radio timeouts remain limitations.
The user separately reports a preliminary 25 m pool / about 5 m depth test; there
is no agent-run controlled range, waterproof-rating or physiological validation.

### Historical verification snapshots (through 2026-11-22)

The entries below document earlier profiles/results, not the current installed
state. They are superseded by the handoff above.


For explicitly silent diagnostics, use `glove_feather1_silent` and
`glove_lite_silent` with PlatformIO. These inherit the matching bench profiles
but compile with `BUDDY_GLOVE_SILENT`: GPIO32 is locked LOW on every loop, even
after reset, active alarms or a `buzzer on` command. Startup prints
`SILENT DIAGNOSTIC`. Host checks verify this gate while radio work continues.
These profiles retain the same pins, protocol and radio settings. They are not
usable for audible alarm operation.

**At that earlier check, both boards used audible combined bench firmware.** GPIO32 output
is enabled/unlocked; simulation is off, real input is active and both alarms
ended OFF. The latest post-reconnect audible test delivered/acknowledged low
and recovery both ways, with approximately six-second ON/ten-second rest and no
TX timeout during that short run. The prior all-zero-register fault recovered
after unplug/replug through the same adapter; its exact cause remains unproven.
See OPERATIONS.md for actual results. `alerts off` is only a runtime gate and
resets can enable it again; use explicit silent profiles for a persistent lock.
The subsequent repeat was audibly confirmed by the user and again passed both
directed checks, but a Feather timeout during cleanup means the overall session
was not fault-free. Its local synthetic-event report is under ignored data/;
see OPERATIONS.md. This does not establish sustained radio reliability.

Previously, the user requested buzzing and two-way operation restored.
Both normal profiles uploaded successfully; hardware
status confirmed sensors/radios online with alerts enabled and output unlocked.
Compact HR/SpO2/SOS output was checked on each. This supersedes silent diagnostics.
Sensor/communication faults are display-only. Calibrated separation reminders
can still sound while SOS is OFF. `make silence PORT=...`
disables output until alerts on or reset; closing a viewer does not silence it.
New isolated sensor/buzzer profiles have build and host checks, and require
their own operator-run hardware verification. Prior radio/ACK limitations remain.

- Host core, actual firmware scheduler with fake peripherals, and actual sensor
  adapter with fake FIFO/I2C all passed. All three also passed AddressSanitizer and
  UndefinedBehaviorSanitizer checks. Scheduler tests include an 18-second fresh
  low-event stream through ON/rest/repeat, recovery, and missing-ACK exhaustion.
  Seven existing recorder tests passed.
- All eleven firmware environments built successfully. The existing MAX3010x
  I2C_BUFFER_LENGTH redefinition warning remains.
- Upload commands were checked with a simulated uploader, including explicit port
  enforcement, environment selection, arguments containing spaces, and failures.
- Both combined bench profiles were uploaded to the identified Lite and repaired
  Feather. Both radios initialized and exchanged interrupt-driven packets; both
  sensors initialized. Pausing conversions during pointer reset removed the
  immediate startup FIFO overflow observed with the earlier implementation.
- A later 72-second silent-profile check observed no TX IRQ timeouts, sensor
  failures, extra boot banners, serial exceptions or USB port changes. The
  20-second synthetic status phase logged 20 acknowledged status estimates on
  each board. All four manual SOS requests reached the other board; two senders
  nevertheless exhausted their six ACK attempts. Thus silent radio operation
  is established, but reliable acknowledgement is not yet established.
  The Feather's USB path traversed a hub, whereas the Lite used another host
  controller. Without a controlled adapter swap or voltage measurement this
  does not identify the adapter as the cause.
- Synthetic low-oxygen tests demonstrated six-second GPIO buzz commands and
  ten-second rests on both buddies: Lite measured 5.987 s ON / 9.998 s rest;
  Feather measured 5.981 s ON / 9.997 s rest during a separate diagnostic run.
  Confirmed recovery stopped the alarm. These are serial-observed GPIO decisions,
  not a measurement of audible output or physiological accuracy.
- Manual SOS reached each buddy and lasted about six seconds. Remote cancellation
  worked; duplicate packets were logged without restarting the alarm. Dropping
  ACKs caused six attempts followed by DELIVERY_UNCONFIRMED. Muting Lite transmit
  caused the Feather's five-second lost-link state, which cleared after unmuting.
  Nearby calibration collected sufficient packets; a physical warning-distance
  calibration and range assessment were not performed.
- Hardware result is **partial, not a clean pass**. The Feather intermittently
  reported TX timeouts with unexpected operating-mode/IRQ values (including
  mode 0x09 or 0x03). These interrupted fresh status and alarm cycles. A controlled
  1 MHz SPI test did not remove the failure; the normal 8 MHz clock was retained.
  One Feather sensor I2C pointer-read error also occurred and recovered. Wiring,
  radio power/ground, repaired SCK and buzzer supply/interference need checking;
  these observations do not establish the cause.
- Real optical-tap reliability, button wiring, signal quality,
  warning-distance behavior and underwater suitability remain unverified.
  Later user-assisted synthetic checks confirmed audible low-oxygen alerts and
  recovery in both directions, with intermittent freshness/radio interruptions.
  The latest host-only cycle-phase fix is not flashed; physical retesting remains.
  See OPERATIONS.md for current images. No recording, commit or push was performed.

## Presentation-specific profiles

`glove_feather1_demo` / `glove_lite_demo` inherit the bench radio/sensor build and
add `BUDDY_GLOVE_DEMO`. Boot is manual-only for alerts; oxygen mode is bounded,
synthetic-only and suppresses manual triggers. The protocol and calculators are
unchanged. See the presentation demo procedure and future UI fields in
`tools/README.md`. Both peers must run demo profiles and be switched together;
normal firmware does not acquire this selective gating automatically.

The demo live switches independently enable physical manual SOS and real oxygen
SOS on both peers. They require updated demo firmware (`live_controls=1`). The
fixed 98% two-estimate policy is unchanged. Simulation still accepts synthetic
causes only and clears live oxygen arming; Stop both mutes both live switches.
