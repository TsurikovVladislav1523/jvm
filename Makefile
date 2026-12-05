# Запасной вариант сборки без CMake: make, make test, make docs, make clean.
CXX      ?= c++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude
PYTHON   ?= python3

BUILD    := build-make
CORE_SRC := $(filter-out src/main.cpp,$(wildcard src/*.cpp))
CORE_OBJ := $(patsubst src/%.cpp,$(BUILD)/%.o,$(CORE_SRC))
HEADERS  := $(wildcard include/mvm/*.hpp)

all: $(BUILD)/mvm

$(BUILD)/%.o: src/%.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD)/mvm: $(CORE_OBJ) $(BUILD)/main.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(BUILD)/unit_tests: tests/unit_tests.cpp $(CORE_OBJ) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/unit_tests.cpp $(CORE_OBJ) -o $@

$(BUILD):
	mkdir -p $(BUILD)

test: $(BUILD)/mvm $(BUILD)/unit_tests
	./$(BUILD)/unit_tests
	$(PYTHON) tests/run_examples.py ./$(BUILD)/mvm examples

docs:
	doxygen Doxyfile

clean:
	rm -rf $(BUILD)

.PHONY: all test docs clean
