BUILD_DIR ?= work/build
BUILD_TYPE ?= Release

.PHONY: install build run test

install:
	cmake -S . -B "$(BUILD_DIR)" -DCMAKE_BUILD_TYPE="$(BUILD_TYPE)"

build: install
	cmake --build "$(BUILD_DIR)" --config "$(BUILD_TYPE)" --parallel 4

run: build
	"./$(BUILD_DIR)/Tessel_artefacts/$(BUILD_TYPE)/Standalone/Tessel"

test: build
	ctest --test-dir "$(BUILD_DIR)" -C "$(BUILD_TYPE)" --output-on-failure
