# Synthetic glove pipeline and ranging investigation

The user authorized synthesized inputs and unattended host verification while
deferring hardware calibration. These commands do not open USB/serial ports,
flash boards, sound real buzzers, collect physiology or save recordings.

## Run the pipeline

```sh
make test-pipeline
make test-pipeline SIM_SCENARIO=oxygen
make test-pipeline SIM_SCENARIO=manual
make test-pipeline SIM_SCENARIO=dropout
make test-pipeline SIM_SCENARIO=separation
make test-pipeline SIM_SCENARIO=button
make radio-model MODEL_DISTANCE=10
```

`make setup` installs the locked laptop dependencies; a C++11 compiler is also
needed for `test-pipeline`. Without uv, use `python3 tools/simulate_gloves.py`
or `python3 tools/radio_model.py --distance 10`; both tools use only the Python
standard library. Compiler selection follows `CXX`. On macOS the simulator
respects an explicit `SDKROOT`, otherwise uses the compatible installed 15.4 SDK
when present. Compiled host executables live in a temporary directory and are
removed after the run. JSON results go to stdout, not a recording directory.

Two independent processes compile the actual `src/glove.cpp` with the Feather
and Lite pin/identity definitions and bench flags. Their clocks have different
offsets; one scenario crosses uint32 uptime rollover. The simulator feeds the
existing labelled `sim` commands and moves the resulting 54-byte encoded packets
between applications. Actual firmware code handles oxygen confirmation, CRC/
identity decoding, event IDs, ACKs/retries, freshness, manual cancellation,
calibration, reminder scheduling and GPIO decisions.

The synthetic transport assumes 103 ms airtime per packet, quantized on a 10 ms
simulation step, and drops overlapping half-duplex transmissions. This is not a
radio emulator: no RF capture effect, propagation multipath, antenna detuning,
power integrity, precise ISR latency, oscillator drift or sensor waveform is
modeled. RSSI/SNR values are supplied assumptions. The deterministic fake random
streams differ between nodes, matching the fact that real `esp_random()` sources
are independent. A fixed synthetic scenario passing is not a packet-loss or
reliability measurement of the physical gloves.

The sensor adapter is replaced at its estimate boundary; acquisition and optical
estimation are not validated here. `make test-glove` separately exercises matched
FIFO/I2C reads, sensor dropout and the HR gate with fakes. Neither check establishes
physiological accuracy. HR is deliberately unavailable in synthetic oxygen input,
so these cases also verify that HR validity does not gate the oxygen SOS.

## Scenarios and required reactions

| Scenario | Synthetic inputs/faults | Required output |
| --- | --- | --- |
| Oxygen, both directions | 99%, one 97%, sustained 97%, then 98% | No alarm after one low; remote low alarm and rest; ACK handling; confirmed recovery stops output |
| Manual delivery | First event packet lost; duplicate packets; cancellation; ACK dropping | Retry delivers event; duplicates cannot extend six-second manual alarm; cancellation works; missing ACK exhausts bounded retries and reports unconfirmed |
| Concurrent events | Both low; manual plus oxygen recovery; clocks offset and wrapping | Both peers receive low; oxygen recovery does not cancel manual SOS |
| Invalid/link loss | Invalid estimates; complete channel outage; reconnection | Unknown/unavailable, stale oxygen alarm off, link lost visible but silent, reconnection clears link loss |
| Separation | Synthetic nearby RSSI baseline, weaker RSSI, recovery | Relative weak-link warning; two short pulses repeated three times; recovery clears warning |
| Button fallback | GPIO14 held below two seconds, then held longer | No early SOS; one debounced manual event delivered, expires without repeat while held |

The low-alarm cycle regression specifically checks that a freshness gap silences
the output without restarting the cycle when fresh packets for the **same event**
return. A new low event starts a new cycle. Resetting the peer session resets its
alarm state. Missing data is not interpreted as physiological recovery.

The packet collision counts in the JSON report are consequences of the assumed
transport, not observed RF failures. In-flight frames at scenario end may remain
undelivered. Application sequence-gap counters are not exact loss totals because
reordering and local packet-number allocation also affect them.

## Separation is relative link quality, not measured metres

The separation scenario uses **known synthetic distances** 1 m -> 20 m -> 1 m
to generate RSSI using assumed `RSSI(d) = -60 - 20 log10(d/1 m)`. The reference
level and path-loss exponent 2 are test inputs, not measurements of this system.
No inverse RSSI-to-metres conversion is performed by the glove. It calibrates
its normal nearby median, applies its configured 15 dB drop / 3 dB hysteresis /
three-observation policy, and schedules the actual reminder pattern.

This exercises the whole reminder path, while avoiding a claim that 20 m is a
real warning boundary. Body orientation, shielding, antennas and environment can
change signal strength without any distance change. Physical nearby/boundary
calibration remains a later user-assisted step.

## Why current timestamps cannot measure distance

For ideal air propagation, `distance = c * one_way_flight_time`, with
`c = 299,792,458 m/s`. Ten metres takes about **33.36 ns** one way or 66.71 ns
round trip. A one-millisecond clock increment corresponds to 299,792 m of
one-way travel, or 149,896 m of round-trip-inferred separation. Even one
microsecond corresponds to about 300 m one way.

Current packet `sentAt` values are independent board uptimes, not synchronized
RF launch/arrival timestamps. `RxDone` occurs after payload reception, and ACK
latency includes packet airtime, responder scheduling, jitter, retries, and
software service latency. Subtracting an assumed fixed delay does not recover
nanosecond flight time from millisecond quantization and variable delays.

The SX1276/77/78/79 documentation describes packet IRQs; Semtech separately
advertises a dedicated time-of-flight ranging engine on SX1280. That is different
hardware operating at 2.4 GHz, not a firmware setting for the current RFM96W.
It also does not establish underwater suitability.

`tools/radio_model.py` reconstructs distance only from explicitly synthetic,
shared-clock one-way ToF. Its function rejects uptime, RxDone and ACK timestamp
sources. Hardware-measured distance is always `null`, rather than a false number.

## Radio speed in water: useful physics, not a ranging implementation

For a lossless nonmagnetic medium, phase velocity is approximately
`c / sqrt(relative_permittivity)`. At an illustrative relative permittivity of
81 that is about 33.3 million m/s. Real water is lossy and dispersive: salinity,
temperature and frequency affect its complex permittivity/conductivity.

The model implements homogeneous plane-wave propagation using supplied real
permittivity and effective conductivity:

```
omega = 2*pi*frequency
q = conductivity / (omega*permittivity)
alpha = omega*sqrt(mu*permittivity/2)*sqrt(sqrt(1+q*q)-1)
beta  = omega*sqrt(mu*permittivity/2)*sqrt(sqrt(1+q*q)+1)
phase_velocity = omega/beta
absorption_dB_per_m = 20*alpha/ln(10)
```

The CLI's 433 MHz / relative-permittivity-81 / conductivity-0, 0.01 and 4 S/m
examples are illustrative assumptions, not frequency-calibrated material data.
The conductive example gives about 26.0 million m/s phase velocity and 568 dB/m
bulk absorption. These numbers exclude spreading, interfaces and antenna effects;
they do not establish an achievable link range. DC conductivity alone omits
frequency-dependent dielectric loss. **Phase velocity is not packet group
velocity**, so these examples are never used to convert packet latency to range.

There is no universal rule that all 433 MHz underwater links reach only a few
centimetres: primary experiments in raw canal water with purpose-designed bowtie
antennas reported metre-scale communication. That does not transfer to seawater
or the gloves' air-tuned antennas. Treat underwater performance as unvalidated by this literature comparison; later team-reported pool operation is recorded in OPERATIONS.md.

## Primary sources

- [Semtech SX1276/77/78/79 datasheet, Rev. 7](https://cdn.sparkfun.com/assets/7/7/3/2/2/SX1276_Datasheet.pdf): packet timing, RxDone and IRQ behavior, especially pp. 39–41.
- [Semtech SX1280](https://www.semtech.com/products/wireless-rf/lora-connect/sx1280): explicitly identifies its separate ranging/ToF engine and application notes.
- [NICT underwater RF research](https://www2.nict.go.jp/wslab/en/pj_sea.html): seawater conductivity/permittivity and severe attenuation; research at 10 kHz–10 MHz, not a validation of these gloves at 433 MHz.
- [Ryecroft et al., Sensors 2019, 19(8), 1813](https://doi.org/10.3390/s19081813): 433 MHz raw-water experiments with specialized antennas; not seawater or glove validation.

## Historical physical checks and current handoff

The current installed-profile handoff and later successful two-way pressing tests
are in `../OPERATIONS.md`. The chronology below describes earlier checks.


No hardware was opened, calibrated or flashed during the host-only work above.
At the user's later explicit request, both latest combined bench images were
uploaded and directed oxygen/recovery checks ran. Both delivered/acknowledged low
and recovery, but four Feather radio timeouts interrupted timing. Real input was
restored and runtime alerts disabled for quiet cleanup. See OPERATIONS.md for the
latest physical state. Physical button/tap and range validation, plus investigation
of Feather radio register/timeouts, remain.
The subsequent quiet investigation left both boards on compile-time SILENT
profiles. Feather returned all-zero registers even at reduced read speed and
in radio-only isolation; a later unplug/replug through the same adapter restored
normal reads and passed a 60-second silent two-way check. Exact power/contact/
adapter cause and sustained audible reliability remain unverified.
A later user-authorized audible retest restored both latest BENCH profiles and
passed directed low/recovery with GPIO-observed six-on/ten-off timing and no
TX timeout during that short check. At that earlier check both had real input and alerts enabled,
then quiet; the earlier fault's root cause remains unresolved.
Sensor accuracy and underwater operation remain unverified. No commit or push.
