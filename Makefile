CXX := clang++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 -Iinclude
BUILD_DIR := build
CORE_SOURCES := src/recipe_loader.cpp src/plan_compiler.cpp src/persistence.cpp src/engine.cpp src/device_ipc.cpp src/synthetic_data.cpp src/export.cpp
LDLIBS := -lsqlite3

.PHONY: all run run-ipc run-recovery test test-e2e test-sanitize serve serve-recovery clean

all: $(BUILD_DIR)/recipe-engine $(BUILD_DIR)/recipe-engine-tests $(BUILD_DIR)/mock-device

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/recipe-engine: $(CORE_SOURCES) src/main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

$(BUILD_DIR)/recipe-engine-tests: $(CORE_SOURCES) tests/phase1_tests.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

$(BUILD_DIR)/mock-device: $(CORE_SOURCES) mock-device/main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

run: $(BUILD_DIR)/recipe-engine
	./$(BUILD_DIR)/recipe-engine config/demo-recipe.yaml

run-ipc: $(BUILD_DIR)/recipe-engine $(BUILD_DIR)/mock-device
	./scripts/run-ipc-demo.sh

serve: run
	python3 -m http.server 8080 --bind 127.0.0.1 --directory web

run-recovery: $(BUILD_DIR)/recipe-engine $(BUILD_DIR)/mock-device
	sh scripts/run-ipc-demo.sh --recover

test-e2e: $(BUILD_DIR)/recipe-engine $(BUILD_DIR)/mock-device
	sh tests/check-recovery.sh

serve-recovery: run-recovery
	python3 -m http.server 8080 --bind 127.0.0.1 --directory web

test-sanitize: | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE_SOURCES) tests/phase1_tests.cpp -o $(BUILD_DIR)/recipe-engine-sanitize $(LDLIBS)
	./$(BUILD_DIR)/recipe-engine-sanitize

test: $(BUILD_DIR)/recipe-engine-tests
	./$(BUILD_DIR)/recipe-engine-tests

clean:
	rm -f $(BUILD_DIR)/recipe-engine $(BUILD_DIR)/recipe-engine-tests $(BUILD_DIR)/mock-device
