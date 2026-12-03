# Development helpers for MobaBus
#
#   make test       host test of the library on the PC (g++, no board needed)
#   make examples   compile all examples for the Arduino Mega, the universal sketch also for the Nano
#   make upload-nano [SKETCH=examples/universal] [PORT=/dev/ttyUSB0]   flash a Nano (old bootloader)
#   make universal-board   compile the universal sketch for the universal board (STM32G0B1, STM32duino)
#   make upload-dfu        flash it over USB with dfu-util (hold Ident while pressing Reset)

CXX         ?= g++
ARDUINO_CLI ?= arduino-cli
FQBN        ?= arduino:avr:mega
NANO_FQBN   ?= arduino:avr:nano:cpu=atmega328old
SKETCH      ?= examples/universal
PORT        ?= /dev/ttyUSB0
#the debug output of mcp_can takes flash the universal sketch needs on the Nano
NANO_FLAGS  ?= --build-property "compiler.cpp.extra_flags=-DDEBUG_MODE=0"
TEST_DIR     = extras/test
#universal board: USB CDC is the serial monitor (the default Serial is on IO 1/2)
BOARD_FQBN  ?= STMicroelectronics:stm32:GenG0:pnum=GENERIC_G0B1CBTX,usb=CDCgen,xserial=none
BOARD_BUILD ?= build/universal-board

.PHONY: help test examples upload-nano universal-board upload-dfu

help:
	@sed -n '3,8p' Makefile | sed 's/^# \{0,1\}//'

test:
	$(CXX) -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -I$(TEST_DIR)/stub -I. \
		-o $(TEST_DIR)/mobabus_test $(TEST_DIR)/mobabus_test.cpp $(wildcard MobaBus*.cpp)
	$(TEST_DIR)/mobabus_test

examples:
	@for ex in examples/*; do echo "== $$ex"; \
		$(ARDUINO_CLI) compile --fqbn $(FQBN) --library . $$ex || exit 1; done
	@echo "== examples/universal (Nano)"
	@$(ARDUINO_CLI) compile --fqbn $(NANO_FQBN) $(NANO_FLAGS) --library . examples/universal

upload-nano:
	$(ARDUINO_CLI) compile --fqbn $(NANO_FQBN) $(NANO_FLAGS) --library . -u -p $(PORT) $(SKETCH)

universal-board:
	$(ARDUINO_CLI) compile --fqbn $(BOARD_FQBN) --library . --output-dir $(BOARD_BUILD) examples/universal

#the DFU bootloader of the STM32 starts when Ident is held at reset (an empty chip starts it by itself)
upload-dfu: universal-board
	@#74: the chip starts the firmware at once and does not answer the last status request
	dfu-util -a 0 -d 0483:df11 -s 0x08000000:leave -D $(BOARD_BUILD)/universal.ino.bin || [ $$? -eq 74 ]
