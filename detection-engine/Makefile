CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude
BUILD_DIR := build

CORE_SRCS := \
	src/json_mini.cpp \
	src/tokenizer.cpp \
	src/rabin_karp.cpp \
	src/winnowing.cpp \
	src/inverted_index.cpp \
	src/similarity.cpp \
	src/graph.cpp \
	src/ranking.cpp \
	src/engine.cpp \
	src/cli.cpp

DETECTOR_BIN := $(BUILD_DIR)/detector
TEST_BIN := $(BUILD_DIR)/detector_tests

.PHONY: all test clean

all: $(DETECTOR_BIN) $(TEST_BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(DETECTOR_BIN): $(CORE_SRCS) src/main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) src/main.cpp -o $(DETECTOR_BIN)

$(TEST_BIN): $(CORE_SRCS) tests/test_main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_main.cpp -o $(TEST_BIN)

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -rf $(BUILD_DIR)
