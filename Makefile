.DEFAULT_GOAL := help

export UV ?= $(if $(wildcard $(HOME)/.local/bin/uv),$(HOME)/.local/bin/uv,uv)
export PIO ?= $(if $(wildcard $(HOME)/.platformio/penv/bin/pio),$(HOME)/.platformio/penv/bin/pio,pio)
export PORT ?=
export BOARD ?=
export FEATHER_PORT ?=
export LITE_PORT ?=
export NAME ?= capture
export SOURCE ?= unspecified
export NOTES ?=
export REFERENCE_HR ?=
export REFERENCE_SPO2 ?=
export DURATION ?=
export SIM_SCENARIO ?= all
export MODEL_DISTANCE ?= 10
SERIAL_ARGS = --port "$$PORT" --source "$$SOURCE" --notes "$$NOTES" $(if $(strip $(DURATION)),--duration "$$DURATION")

# ============================================================================
# 1. SETUP AND CALIBRATION
# ============================================================================
.PHONY: help setup ports calibrate calibrate-radio check-sensor
help:
	@printf '%s\n' \
	  '=== SETUP / CALIBRATION ===' \
	  '  make setup                         Install locked laptop dependencies' \
	  '  make ports                         Identify connected USB boards' \
	  '  make calibrate-radio PORT=...      Nearby LoRa link calibration (calibrate is an alias)' \
	  '' \
	  '=== FULL TWO-WAY GLOVES (each board senses, sends, receives and buzzes) ===' \
	  '  make upload-all-feather PORT=...    Upload all functions to repaired Feather' \
	  '  make upload-all-lite PORT=...       Upload all functions to Lite' \
	  '  make upload-all FEATHER_PORT=... LITE_PORT=...   Upload both boards' \
	  '  make upload-demo FEATHER_PORT=... LITE_PORT=...   Upload both presentation images' \
	  '  make demo-ui                       Local HTML demo at http://127.0.0.1:8765' \
	  '  make build-demo                    Build presentation images (manual default, synthetic oxygen mode)' \
	  '  make build-glove                   Build both, without uploading' \
	  '' \
	  '=== SEPARATE HARDWARE TESTS (replace firmware on the selected board) ===' \
	  '  make test-sensor BOARD=feather1|lite PORT=...    HR + SpO2 only; silent' \
	  '  make test-original-heart-rate BOARD=feather1|lite PORT=...  Original BPM; radio/buzzer off' \
	  '  make check-sensor PORT=... REFERENCE_HR=...     Inspect raw flow and compare displayed readings' \
	  '  make test-radio  BOARD=feather1|lite PORT=...    LoRa only; silent' \
	  '  make test-buzzer BOARD=feather1|lite PORT=...    Buzzer only; type test/pattern/stop' \
	  '  make test-all FEATHER_PORT=... LITE_PORT=...    Upload both full profiles; open Feather console' \
	  '  Tests are interactive: apply finger contact / type messages or sos; no automatic pass is claimed.' \
	  '  Restore combined operation afterward with upload-all or upload-all-feather/lite.' \
	  '' \
	  '=== LIVE OUTPUT / CONTROLS ===' \
	  '  make test-sos                      Auto-find both gloves; physical press, two-way status, buzzers on' \
	  '  make view PORT=...                 Display HR, SpO2 and SOS; no recording' \
	  '  make press-view PORT=...           Only readiness/press states; fresh baseline, no recording' \
	  '  make console PORT=...              View and type sos/cancel/debug on/debug off/alerts off' \
	  '  make silence PORT=...              Disable buzzer output until alerts on or reset' \
	  '  make enable-alerts PORT=...         Enable normal buzzer output' \
	  '  make record PORT=... NAME=...       Explicitly save and display serial output' \
	  '' \
	  '=== SOFTWARE CHECKS (no uploads or hardware buzzing) ===' \
	  '  make test                          Recorder integrity tests' \
	  '  make test-glove                    Protocol, sensor, display and silent-lock checks' \
	  '  make test-pipeline                 Two-glove synthetic pipeline; no hardware' \
	  '  make radio-model MODEL_DISTANCE=10 Illustrative timing/water physics; no measured range' \
	  '  make test-alert                    Original ESP-NOW alarm policy checks' \
	  '' \
	  '=== LEGACY / DIAGNOSTIC UPLOADS ===' \
	  '  upload-sender / upload-receiver    Original one-way ESP-NOW; PORT required' \
	  '  upload-radio                      Original CAD radio wiring; PORT required' \
	  '  upload-radio-feather1 / upload-radio-lite       Current isolated radio profiles' \
	  '  upload-glove-feather1 / upload-glove-lite       Aliases for full combined uploads' \
	  '  upload-glove-feather1-bench / upload-glove-lite-bench   Synthetic diagnostic builds' \
	  '' \
	  'Close serial viewers before uploads. Attach both radio antennas before radio/full tests.' \
	  'Normal full firmware enables buzzers; view/record do not change firmware or silence alerts.'

setup:
	@"$$UV" sync --locked
ports:
	@"$$UV" run python tools/record.py --list-ports
calibrate-radio: calibrate
calibrate:
	@"$$UV" run python tools/glove_control.py --port "$$PORT" --command calibrate

check-sensor:
	@"$$UV" run python tools/check_sensor.py --port "$$PORT" $(if $(strip $(DURATION)),--duration "$$DURATION") $(if $(strip $(REFERENCE_HR)),--reference-hr "$$REFERENCE_HR") $(if $(strip $(REFERENCE_SPO2)),--reference-spo2 "$$REFERENCE_SPO2")

# ============================================================================
# 2. FULL COMBINED UPLOADS — board names, never fixed sender/receiver roles
# ============================================================================
.PHONY: upload-all upload-all-feather upload-all-lite build-glove
upload-all:
	@if [ -z "$$FEATHER_PORT" ] || [ -z "$$LITE_PORT" ] || [ "$$FEATHER_PORT" = "$$LITE_PORT" ]; then \
	  printf '%s\n' 'Specify distinct FEATHER_PORT=... and LITE_PORT=... before either upload.'; exit 2; fi
	@$(MAKE) --no-print-directory upload-all-feather PORT="$$FEATHER_PORT"
	@$(MAKE) --no-print-directory upload-all-lite PORT="$$LITE_PORT"

upload-all-feather: UPLOAD_ENV = glove_feather1
upload-all-lite: UPLOAD_ENV = glove_lite
build-glove:
	@"$$PIO" run -e glove_lite -e glove_feather1

# ============================================================================
# 3. ISOLATED HARDWARE TESTS / FULL SYSTEM INTERACTIVE TEST
# ============================================================================
.PHONY: upload-sensor upload-buzzer test-sensor test-heart-rate test-spo2 test-radio test-buzzer test-all require-board
require-board:
	@case "$$BOARD" in feather1|lite) ;; *) printf '%s\n' 'BOARD must be feather1 or lite; identify the board before uploading.'; exit 2;; esac
	@if [ -z "$$PORT" ]; then printf '%s\n' 'PORT is required. Run make ports first.'; exit 2; fi

upload-sensor: require-board
	@"$$PIO" run -e "glove_$${BOARD}_sensor" -t upload --upload-port "$$PORT"
.PHONY: upload-original-heart-rate test-original-heart-rate
upload-original-heart-rate: require-board
	@"$$PIO" run -e "glove_$${BOARD}_sensor_original_hr" -t upload --upload-port "$$PORT"
test-original-heart-rate: upload-original-heart-rate
	@$(MAKE) --no-print-directory console PORT="$$PORT"
upload-buzzer: require-board
	@"$$PIO" run -e "glove_$${BOARD}_buzzer" -t upload --upload-port "$$PORT"

test-sensor: upload-sensor
	@$(MAKE) --no-print-directory console PORT="$$PORT"
test-heart-rate test-spo2: test-sensor

test-radio: require-board
	@"$$PIO" run -e "lora_test_$${BOARD}" -t upload --upload-port "$$PORT"
	@printf '%s\n' 'Radio-only: type a message and Enter; run matching radio-only firmware on the buddy.'
	@$(MAKE) --no-print-directory console PORT="$$PORT"

test-buzzer: upload-buzzer
	@printf '%s\n' 'Buzzer-only: type test for one 6-second buzz, pattern for short reminders, or stop. Starts OFF.'
	@$(MAKE) --no-print-directory console PORT="$$PORT"

test-all: upload-all
	@printf '%s\n' 'Full two-way test: apply finger contact; type sos/cancel. debug on shows radio/ACK/calibration details.'
	@$(MAKE) --no-print-directory console PORT="$$FEATHER_PORT"

# ============================================================================
# 4. VIEWING, MANUAL CONTROLS AND OPTIONAL RECORDING
# ============================================================================
.PHONY: view press-view test-sos console record silence enable-alerts
test-sos:
	@"$$UV" run python tools/sos_pair.py $(if $(strip $(DURATION)),--duration "$$DURATION")
view:
	@"$$UV" run python tools/record.py $(SERIAL_ARGS)
press-view:
	@"$$UV" run python tools/press_view.py --port "$$PORT" $(if $(strip $(DURATION)),--duration "$$DURATION")
record:
	@"$$UV" run python tools/record.py $(SERIAL_ARGS) --record "$$NAME"
console:
	@if [ -z "$$PORT" ]; then printf '%s\n' 'PORT is required for the interactive console.'; exit 2; fi
	@"$$PIO" device monitor --port "$$PORT" --baud 115200 --filter send_on_enter
silence:
	@"$$UV" run python tools/glove_control.py --port "$$PORT" --command 'alerts off'
enable-alerts:
	@"$$UV" run python tools/glove_control.py --port "$$PORT" --command 'alerts on'

# ============================================================================
# 5. SOFTWARE CHECKS — never flash hardware
# ============================================================================
.PHONY: test test-alert test-glove test-pipeline radio-model
test-pipeline:
	@"$$UV" run python tools/simulate_gloves.py --scenario "$$SIM_SCENARIO"
radio-model:
	@"$$UV" run python tools/radio_model.py --distance "$$MODEL_DISTANCE"
test:
	@"$$UV" run python -m unittest discover -s test -p 'test_*.py' -v
test-alert:
	@alert_test=$$(mktemp "$${TMPDIR:-/tmp}/buddy-alert.XXXXXX") || exit 1; \
	trap 'rm -f "$$alert_test"' EXIT HUP INT TERM; \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Iinclude test/test_spo2_alert.cpp -o "$$alert_test" && \
	"$$alert_test" && printf '%s\n' 'SpO2 vibration policy tests passed (simulated readings; no hardware).'
test-glove:
	@glove_test_dir=$$(mktemp -d "$${TMPDIR:-/tmp}/buddy-glove.XXXXXX") || exit 1; \
	trap 'rm -rf "$$glove_test_dir"' EXIT HUP INT TERM; \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Iinclude test/test_glove.cpp -o "$$glove_test_dir/core" && \
	"$$glove_test_dir/core" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Iinclude test/test_press_gesture.cpp -o "$$glove_test_dir/press-gesture" && \
	"$$glove_test_dir/press-gesture" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Itest/glove_fakes -Iinclude test/test_glove_app.cpp -o "$$glove_test_dir/app" && \
	"$$glove_test_dir/app" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Itest/glove_fakes -Iinclude test/test_glove_demo.cpp -o "$$glove_test_dir/demo" && \
	"$$glove_test_dir/demo" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Itest/glove_fakes -Iinclude test/test_glove_sensor.cpp -o "$$glove_test_dir/sensor" && \
	"$$glove_test_dir/sensor" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -DBUDDY_GLOVE_SENSOR_ONLY -DBUDDY_GLOVE_HR_QUALITY_GATE -Itest/glove_fakes -Iinclude test/test_glove_sensor.cpp -o "$$glove_test_dir/quality-gated-hr" && \
	"$$glove_test_dir/quality-gated-hr" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Itest/glove_fakes -Iinclude test/test_glove_silent.cpp -o "$$glove_test_dir/silent" && \
	"$$glove_test_dir/silent" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Itest/glove_fakes -Iinclude test/test_glove_sensor_only.cpp -o "$$glove_test_dir/sensor-only" && \
	"$$glove_test_dir/sensor-only" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Itest/glove_fakes -Iinclude test/test_glove_buzzer.cpp -o "$$glove_test_dir/buzzer" && \
	"$$glove_test_dir/buzzer" && \
	$(CXX) -std=c++11 -Wall -Wextra -Werror -Iinclude test/test_heart_quality.cpp -o "$$glove_test_dir/heart-quality" && \
	"$$glove_test_dir/heart-quality"

# ============================================================================
# 6. COMPATIBLE LEGACY AND DIAGNOSTIC SHORTCUTS
# ============================================================================
.PHONY: upload-sender upload-receiver upload-radio upload-radio-lite upload-radio-feather1 upload-glove-lite upload-glove-feather1 upload-glove-lite-bench upload-glove-feather1-bench
upload-sender: UPLOAD_ENV = sender
upload-receiver: UPLOAD_ENV = receiver
upload-radio: UPLOAD_ENV = lora_test
upload-radio-lite: UPLOAD_ENV = lora_test_lite
upload-radio-feather1: UPLOAD_ENV = lora_test_feather1
upload-glove-lite: UPLOAD_ENV = glove_lite
upload-glove-feather1: UPLOAD_ENV = glove_feather1
upload-glove-lite-bench: UPLOAD_ENV = glove_lite_bench
upload-glove-feather1-bench: UPLOAD_ENV = glove_feather1_bench

upload-all-feather upload-all-lite upload-sender upload-receiver upload-radio upload-radio-lite upload-radio-feather1 upload-glove-lite upload-glove-feather1 upload-glove-lite-bench upload-glove-feather1-bench:
	@if [ -z "$$PORT" ]; then printf '%s\n' 'PORT is required for uploads. Run make ports and identify the board.'; exit 2; fi
	@printf 'Uploading %s firmware to %s. Close serial viewers first.\n' '$(UPLOAD_ENV)' "$$PORT"
	@"$$PIO" run -e $(UPLOAD_ENV) -t upload --upload-port "$$PORT"

# ============================================================================
# 7. PRESENTATION DEMO — manual-only default / labelled synthetic oxygen
# ============================================================================
.PHONY: build-demo upload-demo upload-demo-feather upload-demo-lite
build-demo:
	@"$$PIO" run -e glove_feather1_demo -e glove_lite_demo
upload-demo:
	@if [ -z "$$FEATHER_PORT" ] || [ -z "$$LITE_PORT" ] || [ "$$FEATHER_PORT" = "$$LITE_PORT" ]; then \
	  printf '%s\n' 'Specify distinct FEATHER_PORT=... and LITE_PORT=... before either upload.'; exit 2; fi
	@$(MAKE) --no-print-directory upload-demo-feather PORT="$$FEATHER_PORT"
	@$(MAKE) --no-print-directory upload-demo-lite PORT="$$LITE_PORT"
upload-demo-feather: UPLOAD_ENV = glove_feather1_demo
upload-demo-lite: UPLOAD_ENV = glove_lite_demo
upload-demo-feather upload-demo-lite:
	@if [ -z "$$PORT" ]; then printf '%s\n' 'PORT is required. Identify the physical board with make ports.'; exit 2; fi
	@"$$PIO" run -e $(UPLOAD_ENV) -t upload --upload-port "$$PORT"

.PHONY: demo-ui
demo-ui:
	@"$$UV" run python tools/demo_server.py
