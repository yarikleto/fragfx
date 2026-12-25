VERSION  := 0.4.0
GAME_DIR ?= $(HOME)/Library/Application Support/Steam/steamapps/common/csgo legacy
# CS:GO for macOS is x86_64 only, so everything loaded into it must be too.
CXXFLAGS := -arch x86_64 -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -fvisibility=hidden \
            -mmacosx-version-min=11.0 -DGL_SILENCE_DEPRECATION -DAFX_VERSION='"$(VERSION)"'
CORE     := src/core/console.cpp src/core/engine.cpp src/core/encoder.cpp src/core/recorder.cpp \
            src/core/soundtrack.cpp src/core/jobs.cpp src/core/camera.cpp src/core/campath.cpp src/core/hud.cpp
PLATFORM := src/platform/macos/main.cpp src/platform/macos/rebind.cpp
HEADERS  := $(wildcard src/core/*.h src/platform/macos/*.h)
RUST     := Cargo.toml Cargo.lock $(shell find crates -type f)
# fragfx itself runs natively on both kinds of Mac.
RUST_TARGETS := aarch64-apple-darwin x86_64-apple-darwin
TESTS    := build/console_test build/encoder_test build/soundtrack_test build/campath_test build/libafx_testdriver.dylib

all: build/fragfx build/libafx.dylib

build/fragfx: $(RUST) src/core/campath.cpp src/core/campath.h Makefile
	MACOSX_DEPLOYMENT_TARGET=11.0 cargo build --release --locked --package fragfx $(RUST_TARGETS:%=--target %)
	lipo -create $(RUST_TARGETS:%=build/cargo/%/release/fragfx) -output $@

build/libafx.dylib: $(CORE) $(PLATFORM) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -dynamiclib -install_name @rpath/libafx.dylib $(CORE) $(PLATFORM) -framework OpenGL -o $@

build/console_test: tests/console_test.cpp src/core/console.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/console_test.cpp src/core/console.cpp -o $@

build/encoder_test: tests/encoder_test.cpp src/core/encoder.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/encoder_test.cpp src/core/encoder.cpp -o $@

build/soundtrack_test: tests/soundtrack_test.cpp src/core/soundtrack.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/soundtrack_test.cpp src/core/soundtrack.cpp -o $@

build/campath_test: tests/campath_test.cpp src/core/campath.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/campath_test.cpp src/core/campath.cpp -o $@

build/libafx_testdriver.dylib: tests/test_driver.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -dynamiclib tests/test_driver.cpp -o $@

test: all $(TESTS)
	DYLD_LIBRARY_PATH="$(GAME_DIR)/bin/osx64" ./build/console_test
	./build/soundtrack_test
	./build/campath_test
	python3 tests/render_test.py
	./tests/encoder_test.sh
	GAME_DIR="$(GAME_DIR)" ./tests/launcher_test.sh

clean:
	rm -rf build

.PHONY: all test clean
