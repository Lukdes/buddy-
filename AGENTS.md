# Buddy Minus agent instructions

These instructions apply throughout this repository. Read this file before
working, then inspect `git status` and the relevant source/configuration. Preserve
existing user changes. Explicit user instructions take precedence over this file.
Read `OPERATIONS.md` for the current handoff and `CHANGELOG.md` for change history.

## Purpose and current scope

Buddy- is the main project for sensor acquisition, live viewing, and optional
recording of heart rate and SpO2 during experiments. Reliable acquisition and
recording come first; prediction algorithm development is currently deferred.
Buddy Plus is a separate analysis project. Inspect its current files when needed;
do not assume it has the same setup or copy its algorithms into this project
without discussing the change.

Recorded estimates are experimental and not clinically validated. Saving an
estimate does not establish its accuracy, and a displayed SpO2 of 100% does not
prove correct sensor operation. Do not design validation around deliberately
inducing dangerous desaturation or blackout.

## Architecture and firmware boundaries

- `platformio.ini` defines separate `sender`, `receiver`, and `heartrate` firmware
  environments. Each has its own entry point; they are not called together by the
  laptop recorder.
- `src/sender.cpp` reads the optical sensor, estimates BPM/SpO2, and sends ESP-NOW
  packets. `src/receiver.cpp` receives packets, prints readings, and calls
  `src/vibration.cpp` to alert the observer. Motor control belongs only on the
  receiver; the sender acquires and transmits measurements.
  `src/heartrate.cpp` is an alternative standalone BPM firmware.
- `include/Link.h` defines the shared packet contract. Keep sender and receiver
  compatible when an approved change affects that contract.
- `tools/record.py` is the separate laptop serial viewer/recorder. See
  `tools/README.md` for its interface and recording guarantees.
- `src/glove.cpp` and `src/glove_sensor.cpp` are the separate, experimental
  combined LoRa glove firmware for `glove_lite` and `glove_feather1`. Both gloves
  acquire measurements and can alert their buddy through GPIO32 buzzers.
  `include/glove/` owns this versioned protocol and timing logic. See
  `tools/GLOVE.md` for board wiring, synthetic bench builds, and verification.
  The receiver-only motor rule above applies to the original ESP-NOW firmware.
- Both LoRa gloves have the same functional role: sensing, sending, receiving and
  buzzing. Use Feather/Lite board names for their combined upload commands.
  `upload-sender` and `upload-receiver` remain the older ESP-NOW commands.
  Normal glove output is compact HR/SpO2/SOS; `debug on` restores diagnostics and
  the latest retained error. Invalid or stale estimates must remain unavailable.
  Isolated sensor/radio/buzzer tests replace the selected board's firmware;
  restore normal combined profiles explicitly after such a test.
  Sensor-unavailable, lost-link, radio-error and unconfirmed-delivery faults are
  printout-only: do not add audible technical-fault reminders. Preserve SOS
  patterns and the separate calibrated weak-link/separation reminder.
- Combined glove firmware uses the original Maxim BPM calculator by default,
  retaining contact, library-validity and 30–220 BPM checks. The added HR quality
  analysis is diagnostic-only unless explicitly enabled for a comparison build;
  do not silently restore its rejection gate in normal/bench firmware. HR mode
  must not change SpO2 estimation, oxygen SOS, radio or buzzer behavior.
- While the user is away, the current authorization covers synthetic host
  pipeline tests and propagation research, not hardware calibration. Keep
  synthetic estimates/channel distances labelled. SX127x uptime/RxDone/ACK
  timestamps must not be presented as measured time-of-flight or distance.
- Optical manual SOS triggers on confirmed press onset, not a timed hold or tap
  count. Process incoming samples causally, freeze the pre-press reference on a
  candidate, and queue one SOS after a brief noise confirmation. Require observed
  release before rearming; reset/contact loss must not bypass the latch. Keep
  this separate from unchanged oxygen SOS policy and BPM calculation. Reject
  unstable startup baselines using independent quality checks and confirmation;
  never clamp movement into a usable band or gate physiological acquisition merely
  because manual-gesture learning is incomplete. Signal change alone is not proof
  of intentional pressure.

Discuss proposed firmware, sensor-setting, estimation, and packet-format changes
with the user before implementing them. In particular, do not change the three
existing firmware entry points as a side effect of recording work. Routine
documentation and laptop-tool changes within the requested scope can proceed.
Do not flash hardware or interrupt an active recording without user authorization.

## Coding and update habits

- Keep changes small and focused. Follow the surrounding style and avoid unrelated
  refactoring. Use clear names and comments that explain non-obvious decisions.
- Preserve missing/invalid readings and errors; do not silently replace them with
  plausible values, smooth the original capture, or claim unverified fixes.
- Update `tools/README.md` when commands, output formats, or setup steps change.
  Update this file when an agreed project rule or workflow changes.
- Update `OPERATIONS.md` when handing off an operational change, including what
  was verified and what still needs hardware testing. Keep personal experiment
  details in ignored local data rather than the tracked handoff.
- Keep experimental notes with local recordings. This file records durable rules,
  not a running diary of individual experiments.
- Report what changed, what was checked, and what still needs hardware validation.
  Do not commit or push unless requested.
- For user-coordinated sensing sessions, agree on readiness and announce the
  start/duration. As soon as collection ends, tell the user the session is over
  and they may remove their finger, before beginning analysis. State whether
  enough data was collected and distinguish stopped collection/released ports
  from firmware that remains powered. Clearly coordinate any additional run.

## Before every GitHub push

1. Review all commits and changes included in the proposed push.
2. Update the root `CHANGELOG.md` before committing the final documentation for
   that push; create it if it does not exist. Add a dated entry describing what
   changed, why, the checks actually performed and their results, and any known
   limitations or remaining work. Summarize the full work included in the push,
   not just the last edit. Keep previous entries as history.
3. Update relevant usage/setup documentation and this file if the workflow or
   agreed rules changed. Keep recordings, personal details, and machine-specific
   configuration out of the change log.
4. Check the final diff and Git status, confirm ignored data is excluded, and
   include the change log update in the commits being pushed. If more changes are
   made afterward, refresh the entry before pushing.
5. Push only when the user has requested or authorized it. Afterward, report the
   actual outcome; do not describe an unattempted or failed push as completed.

## Recording and data handling

- Viewing is optional and must save no recordings. Recording must remain a
  separate explicit action that also displays the current serial output.
- Save recordings in unique directories under `data/raw_records/`, containing
  `serial.txt` and `metadata.json`. Never overwrite an existing capture.
- Preserve the received bytes in `serial.txt`, including partial lines and errors.
  Keep metadata separate; laptop timestamps are not sensor acquisition timestamps.
- `SOURCE`/`--source` is a metadata label for firmware already running, not a
  firmware selector. The recorder cannot recover raw red/IR samples that firmware
  does not print.
- Only one process can own a serial port at a time. Close the other monitor before
  connecting; do not kill an unknown process or an ongoing capture automatically.
- Preserve partial captures after disconnects and clearly record their status.
  Keep original captures unchanged when producing later derived data.
- All of `data/` stays out of Git, including personal recordings and downloaded
  datasets. Use only publicly available external datasets under the current scope.
  Do not contact dataset authors on the user's behalf without explicit permission.
- Do not force-add ignored data, credentials, local environments, or editor state.
  Ignoring files is not a backup; arrange local-data backups separately.
- Generated poster exports in `output/` and temporary authoring/build files in
  `tmp/` stay local and ignored; do not include them in firmware commits.

## Setup on another computer

Keep this `AGENTS.md`, source, documentation, `Makefile`, `pyproject.toml`, and
`uv.lock` in Git so the workflow travels with the repository. `.vscode/`, `.pio/`,
`.venv/`, Python caches, and `data/` are local and ignored.

Install uv and a compatible Python (currently Python >=3.10). From the repo root:

```sh
make setup
make ports
make view
make record NAME=contact_test_001 SOURCE=sender DURATION=60
make test
```

Use the actual port on that computer when specifying `PORT`; never hardcode a
personal filesystem path or device identifier into shared code. Dependencies are
declared in `pyproject.toml` and locked in `uv.lock`; update them together when
intentionally changing dependencies. If Make is unavailable, use the direct uv
commands in `tools/README.md` (for setup: `uv sync --locked`).

PlatformIO is needed for firmware builds/uploads, not for the uv recording app.
After an approved firmware change, build the affected environment with
`pio run -e <environment>`. Building is separate from uploading.
For an authorized combined upload, use `make upload-all` with both identified
board ports (see `OPERATIONS.md`). The older `make upload-sender PORT=...` and
`make upload-receiver PORT=...` are for original ESP-NOW firmware only. Identify
the physically correct board before selecting its port; the target selects firmware but does not detect board
role. Close active monitors first. `PIO=/path/to/pio` overrides the executable.

## Presentation demo

The separate `_demo` profiles boot in manual-only alert mode while displaying
live estimates. The demo image now supports independent live manual/oxygen SOS
controls, confirmed on both gloves by the HTML toggles. Live oxygen retains the
98% two-estimate confirmation/recovery policy. Simulation entry disables live
oxygen; ending simulation must not silently re-arm it. Oxygen simulation mode
accepts only labelled synthetic oxygen alarms,
suppresses manual triggering and expires after 30 seconds. `demo run` supplies
99/97/98% inputs through the unchanged oxygen policy. Keep both demo peers in the
same mode; `stop` must be sent to both to silence both. Normal/bench profiles,
physiological calculators and protocol remain unchanged. See `tools/README.md`
for commands and localhost presentation integration fields. These profiles do
not establish sensor accuracy or intentional-pressure recognition reliability.

`make demo-ui` serves the local-only HTML controller; connection and mode
activation are explicit in the browser. It owns both serial ports, validates demo
firmware identities, labels synthetic input, and attempts confirmed stop on user
request, browser inactivity and shutdown. Nothing is recorded. Close it safely
before other viewers/uploads. A browser button is not proof of audible output.

## Activating the combined gloves

`make test-sos` is the no-port, two-glove physical pressing monitor. It discovers
supported USB bridges, verifies firmware identities, enables both buzzers and
attempts confirmed silence on exit; it does not upload, record or simulate data.
Agents must still obtain readiness before starting a physical sensing session.

Use the quick start in `OPERATIONS.md` when resuming SOS work. Normal combined
firmware runs sensing/radio autonomously on power-up. Use `make upload-all` with
explicit `FEATHER_PORT` / `LITE_PORT` only when an upload is required; both boards
remain bidirectional. To restore runtime buzzer output, close viewers and run
`make enable-alerts PORT=...` separately for each board. This cannot unlock a
compile-time silent image. `make press-view PORT=...` shows local detector states;
`make console PORT=...` accepts firmware commands. Close the viewer before
`make silence PORT=...`; viewer exit alone does not silence the boards. Do not
interpret these documented steps as permission to upload or begin a sensing run.

## Verification

For recording-tool changes, run `make test` and any relevant focused checks.
For combined-glove changes, run `make test-glove` and build the affected normal
and bench environments. Synthetic sensor injection belongs only to explicit
bench builds and must be labelled in serial output and packet flags. Do not use
sensor desaturation to trigger test alarms. A passed GPIO test does not prove
audible buzzer behavior, physiological accuracy, or reliable SOS delivery.
Transport/file-integrity tests do not validate physiological accuracy. Only claim
a hardware test when it was actually performed. Documentation/ignore-only changes
need consistency and Git-ignore checks, not additional implementation tests.
Before handing off, review the diff and status to ensure local data and machine
configuration are excluded and unrelated user changes are preserved.
