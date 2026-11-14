# Development helpers for MobaBus
#
#   make test       host test of the library on the PC (g++, no board needed)
#   make examples   compile all examples for the Arduino Mega (arduino-cli)

CXX         ?= g++
ARDUINO_CLI ?= arduino-cli
FQBN        ?= arduino:avr:mega
TEST_DIR     = extras/test

.PHONY: help test examples

help:
	@sed -n '3,5p' Makefile | sed 's/^# \{0,1\}//'

test:
	$(CXX) -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -I$(TEST_DIR)/stub -I. \
		-o $(TEST_DIR)/mobabus_test $(TEST_DIR)/mobabus_test.cpp MobaBus.cpp MobaBus_Module.cpp
	$(TEST_DIR)/mobabus_test

examples:
	@for ex in examples/*; do echo "== $$ex"; \
		$(ARDUINO_CLI) compile --fqbn $(FQBN) --library . $$ex || exit 1; done
