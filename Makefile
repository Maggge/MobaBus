# Development helpers for MobaBus
#
#   make test       host test of the library on the PC (g++, no board needed)
#   make examples   compile all examples for the Arduino Mega, the universal sketch also for the Nano
#   make upload-nano [SKETCH=examples/universal] [PORT=/dev/ttyUSB0]   flash a Nano (old bootloader)

CXX         ?= g++
ARDUINO_CLI ?= arduino-cli
FQBN        ?= arduino:avr:mega
NANO_FQBN   ?= arduino:avr:nano:cpu=atmega328old
SKETCH      ?= examples/universal
PORT        ?= /dev/ttyUSB0
TEST_DIR     = extras/test

.PHONY: help test examples upload-nano

help:
	@sed -n '3,6p' Makefile | sed 's/^# \{0,1\}//'

test:
	$(CXX) -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -I$(TEST_DIR)/stub -I. \
		-o $(TEST_DIR)/mobabus_test $(TEST_DIR)/mobabus_test.cpp $(wildcard MobaBus*.cpp)
	$(TEST_DIR)/mobabus_test

examples:
	@for ex in examples/*; do echo "== $$ex"; \
		$(ARDUINO_CLI) compile --fqbn $(FQBN) --library . $$ex || exit 1; done
	@echo "== examples/universal (Nano)"
	@$(ARDUINO_CLI) compile --fqbn $(NANO_FQBN) --library . examples/universal

upload-nano:
	$(ARDUINO_CLI) compile --fqbn $(NANO_FQBN) --library . -u -p $(PORT) $(SKETCH)
