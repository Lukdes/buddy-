# Standalone RFM96W test

`src/lora_test.cpp` is isolated in the `lora_test` PlatformIO environment.
It targets the Adafruit HUZZAH32 ESP32 Feather shown in the wiring photo,
using its labeled SPI pins (`featheresp32` board configuration).
The existing default environment and sensor/receiver firmwares are unchanged.

Power off before wiring. Use these GPIO numbers, not physical pin positions:

| RFM96W | ESP32 |
| --- | --- |
| VIN | 3V3 |
| GND | GND |
| RST | GPIO27 |
| CS | GPIO33 |
| MOSI | MOSI / GPIO18 |
| MISO | MISO / GPIO19 |
| SCK | SCK / GPIO5 |
| G0 / DIO0 | GPIO15 |

Leave EN and G1–G5 disconnected. Attach a 433 MHz antenna before transmitting.
G0/DIO0 uses GPIO15 to match the CAD reference. This test polls the radio
over SPI, so successful initialization does not verify the G0 connection.
If external wiring prevents boot, disconnect power before isolating connections.
Disconnect any vibration module from GPIO27 before using that pin for radio reset.

Build without uploading:

```sh
pio run -e lora_test
```

When ready to replace the firmware on the physically identified test board,
close other serial monitors/recorders and run these commands using its actual port:

```sh
make upload-radio PORT=<test-board-port>
pio device monitor -p <test-board-port> -b 115200
```

The Make shortcut requires an explicit port and supports `PIO=/path/to/pio`.
Without Make, use `pio run -e lora_test -t upload --upload-port <test-board-port>`.
Use your installed PlatformIO executable if `pio` is not on PATH. Reset the
board after opening the monitor to see startup output. `PASS` means the radio
initialized over SPI; failure suggests checking wiring and power.

The test listens by default. Type a word or sentence and press Enter to send it at 5 dBm.
For example, `hello` + Enter appears as `RX 5 bytes: hello` on the other board.
Both CR and LF line endings work. Blank lines are ignored. Messages over 255
bytes are rejected in full; nothing is sent. Backspace edits the current line
until overflow; after overflow, press Enter to discard and start again.
`t` or `T` + Enter sends a numbered test packet;
there is no automatic repeat. TX completion alone does not prove reception.
For an over-the-air test, use a second ESP32/RFM96W running this sketch with
its own matching wiring. After updating this firmware, re-upload to each board that will send typed text.
Send from one board and look for `RX` plus the matching
packet number on the other, then test the reverse direction. Both use 433 MHz,
SF7, 125 kHz bandwidth, coding rate 4/5, sync word 0x12 and CRC enabled.

Library API: <https://github.com/sandeepmistry/arduino-LoRa/blob/master/API.md>
Radio guide: <https://learn.adafruit.com/adafruit-rfm69hcw-and-rfm96-rfm95-rfm98-lora-packet-padio-breakouts>


## ESP32 Lite wiring profile

For the confirmed ESP32 Lite wiring from the glove bring-up notes, use
`lora_test_lite` (generic ESP32 build configuration `esp32dev`):

| RFM96W | ESP32 Lite GPIO |
| --- | --- |
| VIN | 3V3 |
| GND | GND |
| SCK | 18 |
| MOSI | 23 |
| MISO | 19 |
| CS | 33 |
| RST | 27 |
| G0 / DIO0 | 25 |

```sh
make upload-radio-lite PORT=<lite-board-port>
make view PORT=<lite-board-port>
```

Press RESET to see startup pins and the initialization result. Without Make:
`pio run -e lora_test_lite -t upload --upload-port <lite-board-port>`.
The `lora_test` / `upload-radio` profile uses the Feather CAD pins above.
The notes also describe a repaired Feather board with SCK26 and G0=25;
use the board 1 profile below for that hardware. The test still polls for packets.


## Feather board 1 wiring profile

The bring-up notes report a failed SCK pad on board 1. For that board, use
`lora_test_feather1` with SCK26/A0, MOSI18, MISO19, CS33, RST27, and G0=25/A1.
Power is 3V3 with common ground. Verify the actual wiring before choosing a profile.

```sh
make upload-radio-feather1 PORT=<feather-board-port>
make view PORT=<feather-board-port>
```

This uses the same radio settings as the Lite profile. With both 433 MHz antennas
attached and both boards powered, send a short message from one radio's serial
monitor and check the other for the matching RX text. Repeat in the reverse
direction. SPI initialization alone does not establish delivery.
