# Change log

## 2026-12-04 — Separate demo modes and local HTML presentation

- Add explicit Feather/Lite `_demo` profiles with manual-only alerts at boot;
  live HR/SpO2 remain visible without causing oxygen buzzing. Normal/bench
  policies, physiological calculators, oxygen confirmation and packet format
  retain their existing behavior.
- Add bounded manual/oxygen mode controls and a labelled 99/97/98% script.
  Oxygen mode suppresses manual triggers and accepts only fresh synthetic buddy
  low status. Demo weak-link sounds are suppressed. Mode switches clear local
  queued/active alarms; both boards must receive stop to silence both outputs.
- Add `make demo-ui`, a loopback-only HTML controller with automatic two-board
  discovery and verified demo identities. It coordinates modes and shows live
  versus synthetic readings, validity/freshness, press state, packet ACK, buddy
  receipt, buzzer output and radio faults. No recordings or external web services.
  Explicit stop, safe disconnect, browser inactivity and shutdown attempt silence.
- Separate the real-time Feather/Lite cards from a labelled Simulation panel.
  Synthetic oxygen has its own API field and readout; the source's unreported
  real estimates remain unavailable during injection. Reduce explanatory text
  and move detailed events into a collapsed Activity panel.
- Add separate Feather/Lite simulation panels and automatic sequential testing
  in both directions, retaining independent results. Expose actual received
  synthetic oxygen with freshness expiry. Stop or browser inactivity prevents
  the pending reverse leg. The new sequence is host-tested, not yet physically
  verified as an automatic two-leg run.
- Add independently confirmed Manual SOS / Low-oxygen SOS switches for both
  live gloves, including real local oxygen state and received SOS cause display.
  Demo firmware advertises live-controls support; simulation clears live oxygen
  arming so timeout cannot restore it. Normal/bench policies, threshold logic and
  packet format are unchanged. Added host checks for all four toggle combinations.
- Sequence results require a synthetic low followed by synthetic recovery received
  in matching phases; unavailable data and sequence timeout cannot claim recovery.
  Add build/upload commands, status validity fields and operational documentation.
- Verification: 61 Python tests passed, including fake serial controller tests and
  isolated loopback HTTP checks; 10 host C++ suites passed. Six existing synthetic
  pipeline scenarios and six normal/bench/demo builds passed during this change;
  both final demo profiles also built/uploaded successfully. JavaScript syntax
  and Git whitespace checks passed. Existing `I2C_BUFFER_LENGTH` warning remains.
- Hardware: synthetic low alarm and buddy buzzer output reached both directions.
  Forward logs showed recovery; reverse recovery was not confirmed. Output had
  additional interruptions, and Feather subsequently reported radio unavailable.
  Both alerts/GPIO outputs were confirmed off, and ports released after reconnect
  refusal. No new physical press run or audible confirmation was performed.
- Follow-up: direct serial checks found both radios responding, with 16 successful
  Feather register probes and packet transmit/receive counts. Updated demo images
  with live controls uploaded successfully to both. All four effective live switch
  combinations were confirmed on both real boards through the HTML controller;
  both buzzers were off afterward. No physical press or real oxygen alarm was
  induced, and intermittent radio reliability remains unresolved.
- Latest operator feedback: the current demo was reported working. Inconsistent
  optical contact still degrades sensing; no contact-robustness or physiological
  accuracy validation is claimed. Prior intermittent RF failures remain a known
  limitation rather than being attributed solely to skin contact.
- Remaining: repeat both recovery checks
  using the stricter UI result logic, then coordinate physical pressing. The HTML
  page was inspected in the local browser. Software tests do not establish sensor
  accuracy, intentional-pressure reliability, audible behavior or radio range.

## 2026-12-03 — No-port two-way physical SOS monitor

- Add `make test-sos` and the laptop-only `tools/sos_pair.py`. Discover exactly
  two supported USB bridges, verify one node 1 Feather and one node 2 Lite using
  actual firmware status, and enable both outputs only after identity/radio/
  silent-lock checks. Keep both serial streams open for physical pressing in
  either direction; show labelled READY/press, matching manual ACK, buddy receipt
  and manual/oxygen buzzer output without crowded physiology/raw logs.
- Exit attempts to silence both boards, verifies alerts/buzzer status and closes
  both handles, reporting failures rather than claiming silence. Refuse missing,
  ambiguous, busy, unidentified or compile-time silent connections. No firmware
  upload, simulated sensor input or recording; press-onset behavior is unchanged.
- Update Make help, usage, agent rules and handoff with the one-command workflow.
- Verification: all 46 Python tests passed, including fake two-board discovery,
  reversed port/firmware identities, both event directions, output enablement,
  locked/unknown/busy cases, failed-enable cleanup and line-framing checks. Make
  routing tests confirm no port argument or uploader call; help and dry run,
  whitespace and ignore checks passed. Firmware was unchanged and was not rebuilt
  or flashed. The new laptop monitor still needs a user-coordinated physical run.

## 2026-12-02 — Make-command activation quick start

- Add an ordered setup/port-identification, optional combined upload, two-board
  alert enablement, quiet press display, console and silence workflow to the
  operational handoff. Explain autonomous firmware operation, normal versus
  compile-time silent profiles, and console commands versus shell commands.
- Link the workflow from the agent instructions and tools guide; clarify that
  legacy sender/receiver uploads select ESP-NOW rather than two-way LoRa gloves.
  Record the previously published SOS baseline commit and correct main tracking.
- Documentation only. Checked all referenced Make targets with dry runs, help
  output, whitespace and ignore rules. No firmware/source change, new hardware
  upload, sensing session or physiological accuracy claim.

## 2026-12-02 — Publish combined two-way LoRa SOS firmware and handoff

- Add the Feather board 1 / ESP32 Lite combined firmware, shared versioned
  protocol, matched optical acquisition and active-buzzer scheduling. Both nodes
  sense/send/receive/alert; original ESP-NOW entry points remain separate.
- Include 98% experimental oxygen confirmation/recovery, six-second/ten-second
  buddy cycles, immediate optical press-onset manual SOS, release/rearm, optional
  GPIO14 button fallback, ACK/retry/session/duplicate/freshness handling and
  printout-only technical faults. Preserve original Maxim BPM by default;
  additional HR quality rejection remains opt-in. Personalized prediction is
  not integrated into this firmware.
- Include normal, explicit synthetic bench, persistent silent, sensor-only and
  buzzer-only profiles; repaired-board radio mappings; sectioned Make commands;
  compact serial output, interactive controls, quiet press viewing, sensor checks,
  host pipeline simulation and documented RSSI/timestamp limitations.
- Replace the accumulated operational diary with a current source map, wiring,
  commands, policies, verification status and limitations. Correct stale HR-gate
  and installed-profile descriptions. Keep generated posters/build assets ignored;
  recordings, datasets and machine configuration remain excluded.
- Previously coordinated hardware tests verified manual pressing SOS and audible
  response in both directions, matching ACKs and release/rearm. Earlier labelled
  synthetic 97% -> 98% hardware checks verified oxygen SOS/recovery both ways.
  These are functional results, not physiological accuracy, false-trigger-rate or
  bounded-latency validation. Last verified normal profiles were runtime-silenced
  after cleanup; resets can enable output again. No hardware flashed for this push.
- Fresh checks: all 37 Python tests, nine C++ glove suites and all six synthetic
  process-pipeline scenarios passed. All 19 PlatformIO environments built:
  legacy sender/receiver/heartrate/vibration/radio, board-specific radios,
  combined normal/bench/silent/sensor/original-HR-sensor and buzzer profiles.
  Existing MAX3010x I2C_BUFFER_LENGTH warnings remain. Git whitespace and ignore
  checks passed; generated/personal data is not part of the firmware changes.
- Known limits: intermittent Feather radio timeouts/all-zero reads, pressure/contact
  false triggers, physiological calibration and controlled range/depth/sealing
  evaluation remain unresolved. Team-reported pool operation is distinguished
  from agent-run controlled testing in the handoff. Do not interpret ordinary
  radio timestamps as time-of-flight or metre distance.

## 2026-11-23 — Two-way pressing SOS demonstration

- Reverse Lite pressing test also generated one matching manual SOS at Feather,
  with buzzer ON/OFF logs about six seconds apart and a matching ACK. Release/
  rearm observed. User confirmed audible response in both directions and Feather
  stopping afterward. Both directions therefore pass serial/GPIO and audible
  functional checks, without establishing broad false-trigger performance or
  bounded end-to-end latency. Both normal images remain installed with runtime
  alerts disabled after cleanup; ports released.

- Interactive retry generated a Feather press-onset event received by Lite with
  manual buzzer output and matching ACK after retries. Release/rearm observed;
  manual output later stopped, with separate oxygen output afterward. Both
  outputs disabled and ports released on cleanup. Exact six-second GPIO timing,
  initially remained unverified; reverse results and audible status are above.
  Memory-only monitoring; no new recording or source change.

- User cleared the previous goal and authorized audible pressing checks in both
  directions. Build and upload the existing normal Feather/Lite combined images;
  both builds/uploads passed and flash hashes verified. No source changes.
- Short memory-only serial checks confirmed sensors/radios online, original BPM,
  buzzer output unlocked and packets received by both peers. Disable runtime
  alerts and release ports pending coordinated pressing readiness. Subsequent
  pressing results are above; no recording saved.
- First coordinated audible attempt reached Feather READY but ended on runner
  input EOF before a deliberate press cue. Lite's observed buzz was oxygen SOS,
  not manual pressing. Cleanup confirmed outputs off and ports released. Use
  an interactive PTY on retry; no firmware or oxygen-policy change.

## 2026-11-23 — Retire tap goal and save future pipeline plan

- Record the user's successful terminal pressing test and decision to retain
  immediate press-onset SOS instead of taps. Supersede the original goal's
  tap-count work; keep the goal paused rather than falsely mark it complete.
- Reorder remaining work around an audible two-way pressing demonstration,
  final-image oxygen SOS/recovery checks, physical weak-link calibration and
  documentation. Keep prior false-trigger/radio limitations separate from the
  accepted functional approach and defer broader sensing/range validation.
- Documentation only: reviewed goal status, operational history and saved SOS
  assessments. No firmware change, upload, new recording, commit or push.

## 2026-11-23 — Optical press-and-hold manual SOS (unreleased)

- Add make press-view and a laptop-only quiet detector display, showing readiness/
  press/release and essential contact/error states without HR/raw/radio clutter.
  Start fresh learning via debug on/press-reset, wait for acknowledgement before
  showing READY, handle fragmented/bounded lines, and restore debug off on exit.
  No recording, firmware upload, SOS command or buzzer enablement. Existing
  recorder byte guarantees and firmware behavior remain unchanged. Synthetic
  tests cover filtering, stale/partial input, contact readiness, boot retry,
  acknowledgement timeout, busy/disconnected ports and Make argument routing.
  Physical UI test remains user-run; detector false positives remain unresolved.

- Repeat the unchanged silent detector with user readiness and an explicit quiet
  stage before the press cue. SOS again fires during that stage and reaches Lite;
  stop before requesting a press. Verify/preserve incomplete exact captures and
  separate planned-condition assessment; no TX timeout observed. The conditional
  audible upload remains unperformed. Both boards silent, ports released; onset
  discrimination remains unresolved. No firmware change, commit or push.

- Attempt the requested silent repeat before a conditional audible upload.
  Manual SOS fires before any press cue; user confirms light contact with no
  deliberate press. Lite receives manual events without TX timeout. Stop and
  preserve incomplete exact captures, verify integrity and save the no-press
  label separately. Record this as a false positive; conditional audible upload
  and live buzzer test do not proceed. Both boards stay silent and ports released;
  no firmware change, commit or push.

- Complete a readiness-coordinated silent single-press test of immediate onset.
  One manual SOS event was generated, transmitted, received by Lite and matched
  by ACK; release/relearning returned to READY without another manual event.
  Preserve exact startup/measurement bytes and host cues, verify hashes/counts
  and save separate local assessment. Candidate confirmation was fast, but a
  Feather TX IRQ timeout and retries delayed ACK; this is not proof of bounded
  end-to-end delivery or broad gesture reliability. Both buzzers locked off and
  ports released. No firmware change, commit or push from this physical run.

- Follow the user's explicit immediate-transmission choice: replace hold/plateau
  timing with causal press-onset confirmation. A three-sample median rejects an
  isolated spike; freeze reference on a candidate and require the next qualifying
  sample plus current raw displacement before queueing one manual SOS. No timed
  hold or tap count. Preserve independent startup-quality checks, release latch
  across reset/contact loss, original BPM/SpO2, oxygen SOS and packet contract.
  Add PRESS/onset-latency diagnostics, source press-onset, and press-reset with
  old reset aliases. Manual radio priority/retry behavior remains unchanged.
- Nine C++ suites, six pipeline scenarios, sanitizer checks and ten builds passed.
  Clean-step detection fires 80 ms after first changed sample in host checks;
  sampling phase and RF scheduling/airtime/retries are additional latency, not
  instantaneous delivery proof. Add single/double-glitch, stale-median, gap/reset,
  pulse-wave, startup, one-shot/rearm and rollover coverage. Offline replay still
  includes events outside intended press periods; pressure intent remains
  unvalidated. Upload both silent profiles with flash verification for bench
  testing; post-upload checks confirm onset commands, original BPM, initialized
  radios and buzzer lockout, with ports released. No new sensing recording,
  commit or push.

- Complete the recorded baseline-quality hold check with the corrected runner.
  Preserve exact startup/measurement captures and host cues, verify integrity and
  save separate assessments. Baseline passed without an excessively broad band;
  no manual SOS generated/received. Late hold candidates reset as unstable and
  canceled before two supported seconds. Contact valid, no TX timeout observed.
  Baseline improvement does not establish manual-gesture reliability; reference
  tracking of gradual displacement remains a follow-up concern. Release ports
  with buzzers locked off; no firmware change, commit or push from this run.

- Retry the baseline-quality physical check after readiness. Baseline passes,
  but runner wrongly rejects a signal transition after the press cue and before
  its later control command. Preserve and integrity-check incomplete recordings;
  save separate assessment rather than call it a complete hold result. Correct
  only the temporary runner's post-cue guard and live row display. Release ports
  with buzzers locked off. No firmware change, commit or push.

- Begin a user-ready recorded baseline-quality check, including raw learning and
  host cue metadata. READY passes, but agent misses the control prompt in verbose
  output and runner times out before a deliberate press command. Preserve both
  incomplete recordings unchanged, verify integrity and save separate baseline-
  only assessment. No manual SOS; do not count this as a failed hold test. Release
  ports with buzzer lockout intact, extend operator allowance for a coordinated
  retry. No firmware change, commit or push from this attempted session.

- Tighten only manual-gesture baseline learning: independent residual-range and
  raw-span bounds relative to mean IR prevent noisy startup movement defining
  its own huge band. Require another 500 ms of acceptable, centered windows;
  restart on rejected input/contact/sample gaps. Reject rather than clamp noisy
  baselines. Add learning-state/range/span/drift diagnostics and startup/noise/
  confirmation-gap regressions. Preserve HR/SpO2 computation, oxygen SOS policy,
  artifact handling and protocol; adapter test confirms estimation continues
  while gesture learning rejects noise.
- Nine C++ suites, six pipeline scenarios, sanitizer checks and ten builds passed.
  Offline replay of the recorded part of the failed run now learns a small band
  and detects a hold; original preflight raw was absent, so this does not validate
  the prior startup or physical fix. Persistent-contact false positives remain.
  Upload both silent profiles with flash verification and confirm original BPM,
  initialized radios and buzzer lockout; release ports. Prepare next explicit
  recording to include raw baseline reset and host cue metadata. No new physical
  sensing run, commit or push from this update.

- Run the first physical plateau-detector check after user readiness. Initial
  preflight stops before capture; review and correct a coarse runner readiness
  flag, then coordinate a fresh start/press/relax sequence. No manual SOS or
  candidate appears: preflight accepted an excessively broad learned band.
  Contact remained valid, ordinary ACKs continued, no TX timeout observed.
  Verify both exact captures and save separate assessments. Ports released,
  buzzers locked off; baseline-quality failure remains unresolved. No firmware
  change, commit or push from this run.

- Replace the adjacent-step gate with rest/transition/hold/release detection.
  Reject drifting/transient startup windows before learning a reference, compare
  a robust recent median with resting contact, freeze on accumulated movement,
  and require a displaced plateau before timing two supported seconds. Continued
  drift restarts timing. Require recovery toward rest before rearm, allowing
  overshoot; retain contact/gap protection and one SOS per qualified hold.
- Add learning/unstable progress and baseline/level diagnostics. Preserve raw
  samples, original BPM/SpO2 math, sensor settings, existing artifact handling,
  oxygen SOS and packet contract. Nine C++ suites, six synthetic pipeline
  scenarios, sanitizer checks and ten builds passed, including gradual changes,
  unstable startup, isolated spikes, continuous drift, pulse-bearing holds,
  negative pulse waves, early release, gaps, rearm and rollover.
- Versioned offline replay detects the latest hold but misses an earlier hold
  and falsely detects a single press followed by persistent shifted contact;
  no-press and three-short-press captures do not trigger. Keep these limitations
  explicit: signal-state detection is not validated pressure intent. Upload both
  silent profiles with flash verification for bench evaluation. No new physical
  sensing recording, commit or push; labelled hold/release/movement testing remains.

- Complete a readiness-coordinated physical test of the adaptive two-second
  revision. Preserve and integrity-check both exact recordings and save local
  assessments. No candidate or manual SOS generated/received despite valid
  contact; large learned variation and the adjacent-step onset gate blocked
  gradual displacement. Normal ACK traffic continued, no TX timeout observed.
  Retain this onset-gate limitation for follow-up rather than claim a physical
  fix. Ports released, buzzers locked off; no firmware change from this run.

- Adapt optical hold detection to the user's relative-change/two-second design:
  retain learned quiet variation, lower the absolute noise guard, allow 300 ms
  onset settling, and time supported absolute deviation in either direction.
  Do not bind the whole hold to its first spike's polarity. Keep early-release,
  contact/gap cancellation and release-before-rearm protection. Add amplitude-
  scaling, biphasic-onset, brief-spike and timing regressions. This is adaptive
  baseline analysis, not a trained pressure classifier or proof of intent.
- Nine C++ suites, six synthetic pipeline scenarios, sanitizer checks and ten
  builds passed. Saved no-press/single-press/triple-press captures do not trigger
  SOS in offline replay; the first recorded hold does. Raw originals unchanged.
  Upload both silent profiles with flash verification; no new sensing recording.
  Original BPM/SpO2 computation, oxygen SOS policy and protocol unchanged.

- Complete the first readiness-coordinated physical hold test with separate
  start/press/relax cues and buzzer lockout. Verify both exact captures and save
  local assessments. Onset qualified but signal reversal canceled the timer;
  no manual SOS generated or received. Contact remained valid, ordinary ACKs
  continued, no TX timeout observed. Release both ports, retain silent output;
  physical hold recognition remains unresolved. No firmware change from the run.

- Replace optical tap counting with a three-second supported hold, following
  the user's three-to-five-second gesture choice. Keep the detrended quiet
  baseline, permit a one-second onset, pause on brief dips, cancel on sustained
  release/contact loss/sample gaps, and require observed release before rearm.
  Resets cannot retrigger a continuously held signal. Add sparse HOLD progress,
  hold-reset with tap-reset alias, and press-hold request diagnostics.
- Preserve original BPM/SpO2 calculation, sensor settings, existing artifact
  invalidation, oxygen SOS rules, packet format and GPIO/serial SOS fallbacks.
  Update gesture documentation and durable project instructions. Verify the
  estimation/artifact code following gesture processing remains unchanged.
- Nine C++ suites, six synthetic pipeline scenarios, gesture sanitizer checks
  and ten affected firmware builds passed. Tests cover trigger timing, polarity,
  dips, early release, reset/contact/saturation/dropout, latch/rearm, pulse waves,
  drift, rollover and actual scheduler/sensor integration. Prior no-press/short
  captures did not produce SOS in offline hold replay; intentional hold behavior
  and motion false positives still need physical verification.
- Initially both USB boards were absent. After user-confirmed reconnection,
  identify both node roles and upload the new silent profiles with flash
  verification. Post-upload serial checks confirm hold-firmware command lists,
  original BPM, initialized radios and buzzer lockout on both boards. Restore
  compact output and release ports. No new recording or intentional hold test;
  physical gesture reliability and delivery remain unverified. No commit or push.

## 2026-11-22 — Experimental two-way glove firmware (unreleased)

- Complete the user-ready silent test of two-press manual SOS. Verify both exact
  captures and save separate assessments. Contact remained valid but no completed
  press counted: candidate excursions stayed below the learned threshold. No
  manual SOS generated/transmitted/received; normal ACK traffic continued without
  TX timeout. Recognition remains unreliable despite the lower required count.
  Release ports with buzzer lockout intact. No firmware change, commit or push.

- Follow the user's revised choice: retain optical taps and trigger manual SOS
  on two completed presses, with a 240 ms minimum onset interval to reject a
  rebound pattern exposed by the lower count. Preserve release/baseline rules,
  six-second cooldown, original BPM/SpO2 math, oxygen SOS and packet format.
  Rename the detector generically and report manual source two-press. Withdraw
  the unfinished five-second optical hold before upload. Nine C++ suites, six
  pipeline scenarios, sanitizer checks and ten builds passed. Offline no-press/
  single-press captures do not trigger SOS; latest triple trace triggers at two.
  Upload both silent combined profiles with flash verification. Physical
  two-press reliability/delivery remains unverified. No recording, commit or push.

- Complete the readiness-coordinated silent retest of the release-window change.
  Two consecutive presses counted; the following candidate exceeded the updated
  one-second cycle limit and reset the sequence. No manual SOS generated or
  received, contact valid, no TX timeout observed. Verify both capture hashes/
  counts, preserve originals and save local assessments. Release ports with
  buzzer lockout intact. Recognition remains unresolved; no firmware change,
  commit or push from this run.

- Allow more forgiving manual gesture releases: extend the cycle maximum to
  1,000 ms, confirm recovery within a 120 ms window despite brief jitter, and
  reduce the inter-press gap to 40 ms. Preserve the original 240 ms rise limit,
  2.5-second sequence and existing acquisition/oxygen SOS policy. Add rapid,
  slower and jittery-release regressions, plus expired-recovery protection.
  Nine C++ suites, six pipeline scenarios, press sanitizer checks and ten builds
  passed. Final replay preserves the no-press/single-press distinction; the old
  triple trace still does not complete SOS. Reject the intermediate slower rise
  setting after a no-press replay false count. Upload both silent combined
  profiles with flash verification; fresh physical retest remains pending.
  No recording, commit or push from this update.

- Run a user-ready, separately cued silent three-press recording on both boards.
  Verify exact capture hashes/counts and save separate local assessments. Two
  completed press events occurred in separate partial sequences, interrupted by
  held-press resets; no manual SOS generated or received. Contact stayed valid
  and no TX timeout observed. Triple-gesture reliability remains unresolved.
  Release ports with buzzers locked off; no firmware change, commit or push.

- Record a readiness-coordinated silent gesture check and honor the user's
  clarification that no intentional press occurred; preserve the original and
  save a separate no-press assessment. Restart with an explicit chat press cue:
  exactly one completed press counted, no manual SOS, contact remained valid.
  Verify both capture hashes/counts and release ports with buzzers locked off.
  Triple-press reliability and delivery still need testing. No firmware change,
  commit or push from these recordings.

- Revise the optical gesture baseline using two seconds of quiet IR samples and
  a gesture-only linear detrend; freeze the full residual range and use a 1.5x
  amplitude threshold with the existing absolute floor. Preserve raw acquisition,
  original BPM/SpO2 math, oxygen SOS policy and gesture timing/release safeguards.
  Add initial-drift invariance/press regressions and broader pulse-rate/phase
  checks. Nine C++ suites, six synthetic pipeline scenarios, press sanitizer
  checks and ten builds passed. Upload both silent combined profiles with flash
  verification; confirm original BPM, initialized radios and buzzer lockout.
  Old-trace replay still rejects slow/held gestures; reliability needs a fresh
  coordinated physical check. Ports released; no new recording, commit or push.

- Repeat the single-press recording with the sensor supported on a flat surface
  and buzzers disabled. Verify capture integrity and save separate local analysis.
  Contact remained valid, but candidates remained below the learned amplitude
  threshold; no press counted or manual SOS generated. Flat support alone did
  not resolve recognition. Release both ports and keep runtime alerts disabled.
  No firmware change, commit or push.

- Complete the ready-coordinated single-press calibration with buzzers disabled.
  Preserve exact local serial bytes, verify metadata hash/count, and save separate
  analysis. Contact remained valid, but the candidate stayed below the learned
  amplitude threshold; no completed gesture or manual SOS. Baseline drift remains
  a suspected contributor, not a verified fix. Stop collection and release ports;
  runtime outputs remain disabled. No firmware change, commit or push.

- Complete a ready-coordinated valid-contact retest with gesture reset at START
  and exact local recordings. Manual SOS still did not trigger: press/release
  timing was classified as held rather than a completed triple gesture. Keep
  observed automatic oxygen buzzing separate from manual success. Verify capture
  integrity, disable outputs, restore compact output and release ports. No TX
  timeout observed; physical gesture recognition remains unresolved. No firmware
  change, commit or push from this run.

- Stop a recorded retest whose Feather contact check failed; retain incomplete
  local captures and separate assessment, verify integrity, disable outputs and
  release ports. Strengthen the operator test guard to require valid contact
  before START. This is not a gesture-performance result. No firmware change,
  commit or push from this attempted run.

- Refine gesture state after the user clarified repeated attempts: freeze the
  initial quiet baseline, preserve valid press counts through small rejected
  candidates, avoid rejecting a still-growing press inside the release band,
  allow partial baseline recovery, and release unqualified offset states promptly.
  Add gesture-only tap-reset and regressions preserving HR/SpO2 readings and manual
  event state. Keep oxygen/radio/buzzer policy unchanged.
- Nine C++ suites, six pipeline scenarios and ten affected builds passed;
  press tests passed address/undefined-behavior sanitizers. Both refined bench
  images uploaded with flash verification and prepared quietly. Update next
  capture to drain pre-START UART and reset the gesture at START. Physical retest
  remains readiness-dependent; originals unchanged. No recording, commit or push.

- Ready-coordinated tuned-detector retest completed with user-authorized exact
  serial recordings for both boards in unique ignored data/raw_records/ folders;
  metadata byte counts/hashes verified. Keep originals unchanged and separate
  derived analysis, excluding leading pre-START UART backlog from gesture counts.
  Physical recognition still failed despite maintained contact: no manual SOS
  generated or received. Adaptive threshold/release behavior needs further tuning;
  synthetic passes are not physical reliability proof. No TX timeout observed.
  End recording, disable raw/debug and runtime outputs, release ports. No new
  firmware change, commit or push from this physical check.

- Tune optical manual SOS to count complete maintained-contact press/release
  excursions of either polarity across multiple samples. Scale thresholds to
  quiet-signal variation, allow a 2.5-second three-press window, and retain contact/
  saturation reset, held-press rejection and cooldown. Add explicit TAP rejection/
  count diagnostics. Preserve raw samples, original BPM/SpO2 computation, oxygen
  SOS rules and packet/radio/buzzer behavior. Existing artifact handling remains.
- Verification: nine C++ suites including press patterns, ordinary pulse-wave
  preservation and real Sensor adapter integration, 28 Python checks, six pipeline
  scenarios and ten affected firmware builds passed. Both bench uploads passed
  flash verification. Physical recognition/false triggers remain pending a
  ready-coordinated test; no new measurement/recording started. No commit or push.

- A maintained-contact gesture repeat still did not generate manual SOS. Keep
  automatic oxygen buzzing distinct from manual gesture success in the handoff.
  Stop collection, restore compact output and release ports; confirm Lite runtime
  alerts disabled to prevent the unrelated oxygen alarm repeating. No recording,
  firmware change, commit or push; gesture reliability remains unverified.

- Ready-coordinated optical three-tap hardware attempt did not generate manual
  SOS; normal radio/ACK traffic continued without observed timeout. Contact-loss
  samples were present; the detector resets on loss. Keep gesture reliability
  unverified and clarify the intended gesture before implementation changes.
  End collection, restore compact output and release ports. No physiological
  recording, firmware change, commit or push.

- At the user's request, make original Maxim BPM the combined-firmware default
  on both boards. Bypass the added HR rejection gate while retaining contact,
  library/range validity and existing acquisition/artifact/dropout behavior.
  Keep the quality check available as an explicit comparison option and preserve
  diagnostic metrics. Identify HR mode at boot and in debug status; clarify
  display-accepted/rejected summary labels. SpO2, oxygen SOS, radio, buzzer and
  packet contract unchanged; original standalone sources untouched.
- Verification: eight C++ suites (default-original and optional-gate behavior),
  28 Python checks, six pipeline scenarios and ten affected builds passed. Upload
  both latest bench profiles with flash verification; runtime confirmed original
  mode, sensor/radio availability, bidirectional traffic and enabled/unlocked
  outputs on both. Simulation off, compact output restored and ports released.
  No new reference/accuracy session, recording, commit or push. Prior radio
  faults and physiological accuracy remain unverified.

- Repeat the audible synthetic two-way alarm/recovery check and save a local
  timestamped event report under ignored data/. User confirmed both buzzers.
  Both directed checks passed with approximately six-second ON/ten-second rest,
  ACKs and recovery; one Feather TX timeout appeared during cleanup afterward.
  Preserve that fault in the report and handoff rather than claim a fault-free
  session. Restore real input and release ports, alerts enabled. No raw
  physiological/audio recording, firmware change, commit or push.

- Restore latest audible bench profiles at the user's request (both uploads
  flash-verified) and repeat synthetic oxygen SOS/recovery in both directions.
  Both delivered low events with ACKs, repeated the alarm and cleared on 98%.
  GPIO-observed ON/rest were 5.995/10.012 s on Lite and 5.982/9.996 s on Feather;
  no TX timeout appeared in this short run. Restore real input/compact output,
  leave alerts enabled and both currently OFF, release ports. No firmware source
  change, commit or push. Earlier fault cause and long-term reliability remain
  unverified; this test does not validate physiological accuracy.

- After the user reconnected Feather through the same adapter, both radios
  returned expected registers and resumed communication. A 60-second silent
  synthetic normal/low/recovery stress check observed 118 received packets and
  60 acknowledged status updates per board, with no reported radio/sensor faults.
  Keep compile-time buzzer locks, restore real input/compact output and release
  ports. No firmware change. Reconnect recovery does not isolate adapter, power
  or contact causation and does not establish long-term/audible reliability.

- Investigate Feather failures with both GPIO32 outputs compile-time locked LOW.
  Quiet baseline repeatedly failed Feather initialization before TX. Add bench/
  silent read-only radio audits: repeated version/mode/configuration reads at
  8 MHz/1 MHz with both CS transaction orders; debug audits on init/TX failure.
- Feather returned all-zero registers in all comparisons; Lite returned expected
  version/configuration. Existing Feather radio-only image also failed with the
  confirmed mapping. Restore both to updated silent combined diagnostics, real
  input and compact output; release ports. Local radio power/reset/SPI access is
  implicated, but exact hardware/adapter cause remains unverified. Physical
  adapter/supply/continuity comparison remains user-assisted work.
- Verification: eight C++ suites (read-only preservation), six synthetic pipeline
  scenarios and six affected builds passed; diagnostic/isolation/restore uploads
  passed flash verification. Runtime alerts off and compile-time locks verified.
  No physiological recording, commit or push; radio settings/protocol unchanged.

- Upload latest combined bench profiles to both identified boards with verified
  flash. Directed synthetic oxygen tests confirmed low-event delivery, GPIO32
  activation, acknowledgements and 98% recovery in both directions. Sustained
  timing did not pass: four Feather TX IRQ timeouts and freshness gaps shortened
  buzzes despite retained cycle phase. An incidental Lite weak-link reminder
  cleared. Restore real input/compact output, release ports, and confirm runtime
  alerts disabled on both for quiet cleanup. Document actual results; hardware
  radio reliability and physiological accuracy remain unresolved. No commit/push.

- Resume unattended work with synthetic host inputs only; no hardware calibration
  or upload. Add a two-process harness for the actual Feather/Lite application,
  independent clocks and wraparound, packet airtime/half-duplex collisions, loss,
  duplicates, ACK failure, button input and synthetic weak-link reminders.
- Fix low-alarm cycle restart after stale-data gaps: output still stops while
  stale, but fresh packets for the same event retain its six-on/ten-off phase.
  A focused regression failed before the fix and passed afterward.
- Add illustrative air ToF and lossy-water propagation calculations, explicitly
  rejecting software/ACK timestamps as ranging evidence. Synthetic separation
  distances are ground truth used to generate channel inputs, not measured
  metres. Document primary sources, limits, commands and remaining physical work.
- Verification: six pipeline scenarios, eight C++ suites, 28 Python checks and
  all ten affected glove builds passed. Whitespace and ignore checks passed;
  original standalone firmware unchanged. No hardware accessed, commit or push.

- Add requested isolated original-BPM comparison profiles and Make commands for
  both boards. Bypass only the added HR quality gate; preserve library/contact/
  range validity, original BPM, raw samples and SpO2 calculation. Restrict the
  bypass to sensor-only builds, label diagnostics and lock radio/buzzer off.
  Eight C++ suites, 24 Python tests and six affected normal/bench/comparison
  builds passed. Feather comparison image uploaded with flash verification;
  physiological comparison has not started. No commit or push.

- Repeat Lite-to-Feather synthetic alarm/recovery with the user present: audible
  Feather buzzing confirmed; receiver logs and ACKs confirmed delivery and 98%
  recovery. No TX timeout appeared in this repeat, but freshness dropouts still
  interrupted alarm timing. Both ended silent with real input restored and ports
  released. This does not establish sustained radio reliability or sensor accuracy.

- Record user-confirmed forward synthetic oxygen activation/recovery and a bounded
  reverse check: Feather received Lite's confirmed low event and 98% recovery,
  drove its buzzer output, and Lite received acknowledgements. Two Feather radio
  timeouts interrupted alarm timing; reverse audible output remains user-verified
  work. Restore real input, compact output and release ports. No firmware changed;
  operational documentation and whitespace checked. Radio reliability remains open.

- Clarify interactive-console entry for synthetic oxygen tests, distinguish
  firmware commands from shell commands, and document recovery/output controls.
  App-terminal readback confirmed both bench uploads passed flash verification;
  the attempted simulation was entered after console exit and never reached
  firmware. The new threshold test and buddy response remain unverified.
  Documentation consistency and whitespace checks passed; no firmware changed.

- Add explicit HR rejection-reason diagnostics and a complete per-window audit
  table (candidate, pulse-implied BPM, repetition score, RMS and decision).
  Preserve reasons from the actual firmware branch rather than guessing from
  rounded fields. No acceptance thresholds or decisions changed. Prior
  summary-only runs cannot be reconstructed into individual rejected windows.
  Seven C++ suites, 23 Python checks and all eight affected builds passed.

- Add the discussed independent IR pulse-periodicity gate for the existing glove
  HR candidate. Weak, nonperiodic or mismatched-period windows become unavailable;
  accepted BPM remains the original estimate. Preserve original raw samples,
  sensor configuration, SpO2 computation, transport and 98% test threshold.
- Add raw/debug HR candidate/quality audit fields and same-run original/accepted
  summaries. No watch-reference value is used by firmware. Verification: seven
  C++ suites, 22 Python checks and all eight affected firmware profiles passed;
  quality tests passed address/undefined-behavior sanitizers. Clean rates across
  30-220 BPM, drift/noise, secondary bumps, wrong-rate candidates, flat signals,
  abrupt steps, source-array preservation and sensor-adapter integration covered.
  A ready-confirmed same-run comparison subsequently showed that candidate
  rejection narrowed the displayed HR range while reducing availability. This
  verifies the live gate behavior, not clinical accuracy or complete calibration.
  Updated Feather sensor-only image uploaded with flash verification; radio and
  buzzer remain inactive. No measurement session starts until user readiness.

- Add a sensor-only, memory-only diagnostic for raw sample flow and displayed
  HR/SpO2 comparisons against supplied references. Preserve outliers, missing
  estimates and timing limitations; no measurement correction, recording or
  firmware upload is performed by the check. Reject synthetic or unlocked/radio
  profiles. Add split-line, unavailable/outlier and timestamp-rollover checks.
  Add the explicit calibrate-radio alias to distinguish LoRa setup from sensor
  reference work. Manual optical SOS tuning is deferred; estimator and 98% test
  threshold remain unchanged.
  All 21 Python checks passed; physical raw-flow/reference comparison remains
  pending the user's app-terminal run. No recording, commit or push was made.

- For the requested sensing check, upload the existing isolated Feather sensor
  profile (flash verification passed), leaving radio inactive and buzzer locked
  LOW. Lite retains normal firmware. Prepare app-terminal viewing and reference
  comparison without saving recordings or changing estimation parameters.
  Accuracy has not been established by the upload or numeric output alone.

- Remove audible sensor-unavailable and communication-fault reminders at the
  user's request. Missing readings remain unavailable in the display; lost
  links, radio failures and unconfirmed delivery retain printout/debug states.
  Preserve manual/low-oxygen SOS and calibrated separation's two-short-pulse
  pattern repeated three times. Link/radio failure cannot create that reminder.
- Verification: all six C++ suites passed, including continuous silence across
  startup grace/cooldown with unknown data/lost buddy, radio-off and failed
  delivery states, and preserved SOS/separation timing. All eight affected
  profiles built. Both normal images uploaded successfully. No commit or push.
  Live checks observed unavailable readings with sound=0/buzzer=0 on both boards
  beyond startup grace while alerts remained enabled; compact display restored.

- Simplify normal live output to HR, SpO2 and SOS, distinguishing manual and
  low-oxygen causes and preserving unavailable values and unconfirmed delivery.
  Add opt-in debug output with retained latest errors and runtime alert controls.
- Separate Makefile setup/calibration, combined board-named uploads, isolated
  sensor/radio/buzzer tests, full interactive test, viewing/recording and software
  checks. Preserve original ESP-NOW upload names; both LoRa boards are two-way.
  Add uv executable discovery for the desktop terminal PATH issue, and checked
  calibration/alert command helpers. Component test images replace running
  firmware; combined uploads restore all functions together.
- Verification: 17 Python checks (including port/board/upload failure cases)
  and six C++ suites passed. All 13 affected profiles built. Both normal combined
  images uploaded successfully; hardware status confirmed sensors/radios online,
  output enabled/unlocked, and compact output. Isolated component hardware tests
  remain operator-run; prior ACK and intermittent radio limitations are not
  claimed resolved. No synthetic SOS, recording, commit or push was performed.

- Add dedicated silent profiles with GPIO32 locked LOW even through alarms,
  resets and buzzer-on commands, plus a host regression check. A 72-second
  hardware retest showed no radio timeouts, sensor failures, extra boot banners,
  serial exceptions or observed USB port changes. Each board acknowledged 20
  synthetic status updates in the status phase. All four manual events reached
  their buddies; two still exhausted ACK retries. The Feather was behind a USB
  hub; adapter causation remains unproven pending a controlled comparison.

- Add bench-only buzzer output gating for quiet radio diagnostics; host scheduler
  checks and both normal/bench builds passed. The user stopped the follow-up
  comparison; restore quiet idle images on both boards. An enabled-buzzer phase
  reproduced a Feather TX timeout, while ACK failures also occurred when quiet.
  Adapter/power causation remains unverified; no adapter swap was performed.

- After bench checks, honor the user's request to stop remaining reminders by
  uploading a temporary quiet idle image to both boards (GPIO32 LOW, no radio or
  sensor activity). Retain combined source; explicit normal-profile uploads are
  needed before resuming. Update the hardware handoff accordingly.

- Add board-specific Lite and repaired Feather LoRa test profiles and Make
  shortcuts, preserving the CAD test and existing ESP-NOW environments. Both
  physical radio profiles initialized; the standalone bench exchange received
  all six matching messages, three each way.
- Add combined glove profiles and labelled synthetic-input bench builds.
  Include configurable 98% two-estimate confirmation, buddy six-second buzz /
  ten-second rest cycles, manual/button/triple-tap SOS, acknowledgements and
  retries, duplicate/event suppression, and explicit sensor/link faults.
- Add flag-only DIO0 IRQ handling with main-loop SPI work, checked paired-sample
  FIFO reads, sensor reconnection, and empirical link-quality calibration.
  Preserve existing sender estimation settings; defer prediction integration.
- Document wiring, protocol, controls, chosen engineering defaults, research
  sources and manual bench checks in tools/GLOVE.md and the handoff.
- Verification: host protocol/logic, actual scheduler with fake peripherals,
  sensor adapter with fake I2C/FIFO, and all seven recorder checks passed. All
  eleven firmware builds passed with the existing MAX3010x buffer warning.
  Simulated upload-argument, port enforcement and failure checks passed.
- Authorized bench uploads initialized both radios and sensors, exercised
  interrupt-driven two-way packets, synthetic six-second/ten-second cycles and
  recovery, manual SOS/cancel, duplicates, six-attempt ACK failure and link loss.
  Pause sensor conversions during FIFO-pointer reset to remove immediate startup
  overflow; stagger routine status updates to reduce synchronized collisions.
  Add radio register diagnostics to distinguish observed Feather failures.
- Hardware verification is partial: Feather intermittently showed unexpected
  radio mode/IRQ values and TX timeouts, plus one recovered I2C read failure.
  A slower 1 MHz SPI diagnostic did not resolve this; retain normal 8 MHz.
  Restore normal profiles after tests; physical wiring/power and audible output,
  tap/button, signal quality and real range checks remain. No claim of
  physiological accuracy, real-world tap reliability, metre-level distance,
  underwater communication, or operational safety is established by these checks.
  No recordings were saved, and no commit or push was performed.

## 2026-11-17 — Match standalone LoRa DIO0 to CAD

- Change lora_test G0/DIO0 from GPIO12 to GPIO15 to match the supplied CAD
  reference. Update the startup pin listing, wiring guide, and operational handoff.
- Verification: lora_test built successfully; upload to the replacement ESP32
  passed flash verification. Serial startup confirmed G0=15, then still reported
  radio initialization failure. No test message was transmitted. Git whitespace
  and ignore checks passed; local data and configuration remain excluded.
- The pin correction does not establish working SPI or RF communication.
  Radio initialization, G0 wiring, and over-the-air delivery remain unverified.

## 2026-11-17 — Main integration, continuous receiver alarm, and LoRa bench result

- Bring local main forward through Luke's main at 4266ee7, including the
  standalone RFM96W test and typed-message support. Preserve the pending receiver,
  bench-test, and documentation changes while resolving the handoff date conflict.
- Keep receiver vibration active while fresh valid SpO2 is below 98%; cancel on
  recovery, invalid/no-contact input, or packets older than two seconds. Remove
  the pulse latch and re-arm requirement. The reusable policy defaults to 100%;
  receiver initialization explicitly sets 98%. Keep the standalone synthetic
  bench test bounded to five seconds.
- Print receiver SpO2 with nine significant digits and identify continuous-v2
  at startup. Update usage and handoff documentation and record the successful
  existing-sender upload to a replacement board.
- Verification: all seven recorder tests and synthetic alarm policy tests passed.
  PlatformIO builds passed for sender, receiver, vibration_test, heartrate, and
  lora_test. The existing MAX3010x I2C_BUFFER_LENGTH warning remains. Whitespace
  and ignore checks passed; data and machine configuration remain excluded.
- No hardware was flashed during Git integration. Earlier sender flash succeeded,
  but sensor acquisition and packet delivery were not verified. Receiver alarm
  transitions and the standalone LoRa RF link still require hardware testing.
- Subsequent LoRa bench check: built and uploaded the existing lora_test firmware
  to the replacement ESP32; the uploader verified the flash. After reset, serial
  output reported radio initialization failure. No test message was transmitted.
  Record this result in OPERATIONS.md; check power, ground, SPI, and reset wiring.
  RF transmission/reception and G0 wiring remain unverified.

## 2026-11-12 — Typed LoRa messages

- Extend the standalone radio test to send a typed word or sentence on Enter,
  with a 255-byte limit, input echo and backspace editing. Accept CR, LF and
  CRLF, ignore empty lines and reject oversized lines in full without sending.
  The numbered `t`/`T` shortcut now also requires Enter.
- Update radio usage instructions and the operational handoff. Existing sensor
  firmware, radio settings and ESP-NOW packet contract remain unchanged.
- Verification: `pio run -e lora_test` passed; Git whitespace and ignored-data
  checks passed. No firmware was uploaded by the agent. Typed-message reception,
  input editing and overflow handling still require hardware verification.

## 2026-11-12 — Standalone RFM96W radio test

- Add an isolated `lora_test` PlatformIO environment and firmware for testing
  two 433 MHz RFM96W radios without changing the sensor sender, receiver,
  heartrate entry points, ESP-NOW packet contract, or default environment.
- Match the HUZZAH32 Feather's labeled SPI pins: MOSI18, MISO19 and SCK5,
  with RST27, CS33 and G0 on GPIO12. Listen for packets and transmit one
  numbered message per serial `t` command at 115200 baud.
- Pin LoRa library version 0.8.0 and document wiring, building, uploading,
  two-board testing, antenna use, GPIO12 boot considerations and GPIO27 conflict
  with the separate vibration module. Update the operational handoff.
- Verification: `pio run -e lora_test` passed using the Feather configuration;
  Git whitespace and ignore checks passed. Data, build artifacts and local
  configuration remain excluded. No agent upload or hardware test was performed;
  initialization, RF reception and G0 wiring still need hardware verification.

## 2026-11-04 — Receiver-only observer vibration

- Move the vibration controller from sender to receiver so the observer receives
  the alert. Sender GPIO27 stays low; sensor acquisition and packet layout remain
  unchanged. Receiver output now includes motor state and threshold.
- Timestamp accepted packets in the receive callback and service pulse timing
  between packets. Stop output after more than two seconds without a fresh packet;
  retain the five-second serial connection-loss warning. No separate link-loss
  vibration pattern is implemented. Arrival age is not sensor acquisition age.
- Preserve the below-97% trigger, bounded five-second pulse, invalid/contact-loss
  cancellation, and recovery re-arming policy. Update Make help, wiring/upload
  instructions, agent architecture notes, and operational handoff.
- Verification: sender and receiver builds and host policy tests passed during
  this change; Git whitespace and ignored-data checks passed. The existing
  library I2C_BUFFER_LENGTH warning remains. No hardware was flashed; receiver
  wiring, motor operation, and packet-loss behavior still need hardware testing.
- Integrate with Luke's main, which already includes the earlier data-logging
  and vibration work through PR #2. Recordings and external analysis stay ignored.

## 2026-11-04 — Sensor-driven vibration alerts

- Add a separate vibration controller to the sender with a configurable default
  threshold of strictly below 97% and one nonblocking five-second pulse. Valid
  recovery re-arms the policy; invalid, stale, or lost-contact input stops it.
- Expose a threshold setter for future integration and print motor state on sender
  USB output. Preserve sensor settings, estimation, and the wireless packet format.
- Add standalone synthetic motor-test firmware and host policy tests. Clarify
  Make help and the two-board upload/view workflow, including receiver recovery.
- Verification for this push: sender, receiver, and vibration_test builds passed;
  host policy tests passed with a compatible SDK selected. Tests cover threshold
  boundaries, pulse duration, recovery, invalid input, and timer rollover.
- Earlier bench testing confirmed physical motor activation and stop; receiver
  recovery confirmed wireless packet reception. No hardware was flashed for this
  push. The separated controller still needs hardware verification; physiological
  accuracy and vibration interference remain unvalidated.
- External-data exploratory analysis remains local under ignored data/. It does
  not change the deployed algorithm. Recordings, datasets, and analysis outputs
  are excluded; Git ignore and whitespace checks passed.

## 2026-11-03 — Explicit firmware upload shortcuts and agent handoff

- Add `make upload-sender PORT=...` and `make upload-receiver PORT=...` to build
  and upload the selected firmware. Require an explicit port to avoid automatic
  selection of the other board, with a configurable PlatformIO executable.
- Document how to identify the sender and receiver, close monitors, upload, and
  resume viewing/recording. The commands cannot verify physical board role.
- Add `OPERATIONS.md` with the current baseline, operational workflow, verification
  limits, and repository context. Link it from the agent instructions and record
  the new upload procedure there.
- Validation: simulated uploader checks passed for both targets, missing-port
  rejection, quoted paths/arguments, and failure propagation. All seven recording
  tests passed; help output and Git whitespace checks passed. No hardware was
  flashed by these checks; firmware sources and the packet format are unchanged.
- Recordings and the detailed local troubleshooting knowledge base remain ignored
  and excluded from this push. Hardware use of the new shortcuts and repeated
  physiological accuracy checks remain pending.

## 2026-11-01 — Correct sender sample pairing

- Read red and infrared from the same queued FIFO sample before advancing,
  avoiding separate fresh-data waits that could skip samples and distort the
  timing assumed by the BPM algorithm.
- Add a sender USB diagnostic reporting processed sample pairs per second and
  the measured interval, with an expected rate of 25 pairs per second.
- Document how to upload to the sensor-connected sender and capture the
  diagnostic. Receiver firmware, packet format, and sensor settings are unchanged.
- Verification: the updated sender built successfully with PlatformIO; the build
  reported a library/framework `I2C_BUFFER_LENGTH` redefinition warning. User-run
  hardware testing confirmed the diagnostic appeared and reported approximately
  the expected sampling rate. `git diff --check` passed.
- Repeated accuracy validation remains pending. The throughput diagnostic does
  not establish signal quality, lossless sampling, or SpO2 accuracy. Personal
  recordings and detailed troubleshooting notes remain local under ignored data/.

## 2026-11-01 — Integrate data logging into main

- Fast-forward `main` to include the data-logging workflow documented below.
  Firmware sources, headers, and PlatformIO configuration retain their original
  versions; the experimental sampling changes and I2C scanner are not included.
- Configure the local checkout to use the personal fork as `origin` and Luke's
  repository as `upstream`, so normal pushes target the fork.
- Verification: all seven `make test` tests passed; `git diff --check` passed;
  no files under `data/` or `.vscode/` are tracked. Local recordings were preserved.
- Sensor communication and physiological accuracy still require hardware
  validation; this integration introduces no sensor-estimation fix.

## 2026-11-01 — Data logging

### Changes and purpose

- Add a separate laptop serial viewer and optional recorder without modifying
  sensor firmware. Viewing saves no files; recording displays and preserves the
  exact received bytes in unique `data/raw_records/` directories.
- Save metadata with UTC session times, source label, notes, byte count, SHA-256,
  and completion status. Retain partial captures after disconnects and identify
  empty recordings explicitly.
- Add uv dependency configuration and lockfile, Make shortcuts for setup, viewing,
  recording, port listing, and tests, plus usage documentation.
- Ignore all local data, VS Code settings, virtual environments, and Python
  caches. Remove previously tracked VS Code configuration from Git while keeping
  the local file.
- Add repository agent instructions covering coding habits, firmware boundaries,
  recording conventions, setup on other computers, and the pre-push change log
  procedure.

### Verification

- `make test`: all seven synthetic transport and file-integrity tests passed.
  Coverage includes view-only behavior, exact byte preservation, metadata/hash,
  disconnects, busy ports, empty captures, unique names, and path traversal.
- `make help`: command descriptions display successfully.
- `git diff --check`: passed. Ignore rules match local recordings, VS Code
  configuration, and the virtual environment; no data files are tracked.
- Confirmed no changes to firmware sources, headers, or PlatformIO configuration.

### Limitations and remaining work

- These tests do not validate physiological accuracy. Heart-rate disagreement
  with the reference device and SpO2 accuracy still require investigation.
- The logger captures existing serial output; raw optical waveforms and sensor
  acquisition timestamps are unavailable unless the firmware prints them.
- Hardware validation was not performed for this push. Prediction development
  remains deferred while acquisition reliability is investigated.
