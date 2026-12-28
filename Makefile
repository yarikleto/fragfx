VERSION  := 0.13.0
GAME_DIR ?= $(HOME)/Library/Application Support/Steam/steamapps/common/csgo legacy
CXXFLAGS := -arch x86_64 -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -fvisibility=hidden \
            -mmacosx-version-min=11.0 -DGL_SILENCE_DEPRECATION -DAFX_VERSION='"$(VERSION)"'
CORE     := src/core/console.cpp src/core/engine.cpp src/core/encoder.cpp src/core/recorder.cpp \
            src/core/soundtrack.cpp src/core/jobs.cpp src/core/camera.cpp src/core/campath.cpp src/core/hud.cpp \
            src/core/background.cpp src/core/playback.cpp src/core/control.cpp src/core/note.cpp \
            src/core/killfeed.cpp src/core/killrules.cpp src/core/mute.cpp src/core/text.cpp \
            src/core/pathfile.cpp src/core/pathedit.cpp \
            src/core/pathdraw.cpp src/core/overlay.cpp src/core/flight.cpp src/core/views.cpp \
            $(foreach name,blur cutout effectcanvas effectdrawing effects exposure ffmpeg formats framebuffer glsl layereffects layering layerpictures layers looks materials outputs owners painting passes players presets quad shutter sum take variables,src/core/$(name).cpp)
PLATFORM := src/platform/macos/main.cpp src/platform/macos/rebind.cpp src/platform/macos/window.cpp \
            src/platform/macos/class_table.cpp src/platform/macos/drawing.cpp src/platform/macos/hevc.cpp src/platform/macos/picture_file.cpp src/platform/macos/second_opengl.cpp \
            src/platform/unix/connection.cpp src/platform/unix/locked_file.cpp
HEADERS  := $(wildcard src/core/*.h src/platform/*.h src/platform/macos/*.h)
RUST     := Cargo.toml Cargo.lock $(shell find crates/fragfx crates/fragfx-core third_party -type f)
RUST_TARGETS := aarch64-apple-darwin x86_64-apple-darwin

all: build/fragfx build/libafx.dylib

RELEASE_ENV := MACOSX_DEPLOYMENT_TARGET=11.0 RUSTFLAGS='--remap-path-prefix=$(CURDIR)=/fragfx --remap-path-prefix=$(HOME)=/home'

build/fragfx: $(RUST) $(foreach name,campath effects formats killrules layers looks materials outputs pathfile presets shutter text,src/core/$(name).cpp src/core/$(name).h) src/platform/hevc.h src/platform/macos/hevc.cpp src/core/glsl.cpp src/core/effectprogram.h src/core/rotation.h Makefile
	$(RELEASE_ENV) cargo build --release --locked --package fragfx $(RUST_TARGETS:%=--target %)
	lipo -create $(RUST_TARGETS:%=build/cargo/%/release/fragfx) -output $@

RESHADE  := $(patsubst third_party/reshade/source/%.cpp,build/reshade/%.o,$(wildcard third_party/reshade/source/*.cpp))
build/reshade/%.o: third_party/reshade/source/%.cpp $(wildcard third_party/reshade/source/*.hpp third_party/reshade/source/*.inl third_party/stand-ins/*)
	@mkdir -p build/reshade
	$(CXX) $(CXXFLAGS) -w -Wno-c++11-narrowing -DNDEBUG -Ithird_party/stand-ins -c $< -o $@
build/reshade/effect_symbol_table.o: CXXFLAGS += -O1
EFFECTFLAGS := -isystem third_party/reshade/source
EFFECTLIBS := -framework OpenGL -framework IOSurface -framework CoreFoundation -framework CoreGraphics -framework ImageIO

build/libafx.dylib: $(CORE) $(PLATFORM) $(HEADERS) $(RESHADE) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -dynamiclib $(EFFECTFLAGS) -install_name @rpath/libafx.dylib $(CORE) $(PLATFORM) $(RESHADE) $(EFFECTLIBS) -lobjc -o $@

build/console_test: tests/console_test.cpp src/core/console.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/console_test.cpp src/core/console.cpp -o $@

build/encoder_test: tests/encoder_test.cpp src/core/encoder.cpp src/core/ffmpeg.cpp src/core/formats.cpp src/core/text.cpp src/platform/macos/hevc.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/encoder_test.cpp src/core/encoder.cpp src/core/ffmpeg.cpp src/core/formats.cpp src/core/text.cpp src/platform/macos/hevc.cpp -o $@

build/soundtrack_test: tests/soundtrack_test.cpp src/core/soundtrack.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/soundtrack_test.cpp src/core/soundtrack.cpp -o $@

CAMPATH := $(foreach name,campath pathfile pathedit text,src/core/$(name).cpp)
build/campath_test: tests/campath_test.cpp $(CAMPATH) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/campath_test.cpp $(CAMPATH) -o $@

FLIGHT := $(foreach name,flight views pathdraw campath pathfile text,src/core/$(name).cpp)
build/flight_test: tests/flight_test.cpp $(FLIGHT) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/flight_test.cpp $(FLIGHT) -o $@

CAMERA := $(foreach name,camera campath flight pathdraw pathedit pathfile text views,src/core/$(name).cpp)
build/camera_test: tests/camera_test.cpp $(CAMERA) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/camera_test.cpp $(CAMERA) -o $@

CONTROL := $(foreach name,campath control effects flight glsl killrules layers looks materials outputs pathfile presets shutter text,src/core/$(name).cpp) src/platform/unix/connection.cpp src/core/formats.cpp src/platform/macos/hevc.cpp
build/control_test: tests/control_test.cpp $(CONTROL) $(RESHADE) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(EFFECTFLAGS) tests/control_test.cpp $(CONTROL) $(RESHADE) -o $@

build/note_test: tests/note_test.cpp src/core/note.cpp src/platform/unix/locked_file.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/note_test.cpp src/core/note.cpp src/platform/unix/locked_file.cpp -o $@

build/class_table_test.dylib: tests/class_table_test.cpp src/platform/macos/class_table.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/class_table_test.cpp src/platform/macos/class_table.cpp -o $@

FORMATS := src/core/formats.cpp src/platform/macos/hevc.cpp
build/formats_test: tests/formats_test.cpp $(FORMATS) src/core/text.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/formats_test.cpp $(FORMATS) src/core/text.cpp -o $@

LAYERS := $(foreach name,killrules layers looks materials presets text,src/core/$(name).cpp) $(FORMATS)
build/layers_test: tests/layers_test.cpp $(LAYERS) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/layers_test.cpp $(LAYERS) -o $@

LOOKS := $(foreach name,killrules looks materials text,src/core/$(name).cpp)
build/looks_test: tests/looks_test.cpp $(LOOKS) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/looks_test.cpp $(LOOKS) -o $@

BLUR := $(foreach name,blur framebuffer killrules looks materials quad text,src/core/$(name).cpp)
build/blur_test: tests/blur_test.cpp $(BLUR) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/blur_test.cpp $(BLUR) -framework OpenGL -o $@

build/shutter_test: tests/shutter_test.cpp src/core/shutter.cpp $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/shutter_test.cpp src/core/shutter.cpp -o $@

SUM := $(foreach name,framebuffer quad shutter sum,src/core/$(name).cpp)
build/sum_test: tests/sum_test.cpp $(SUM) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/sum_test.cpp $(SUM) -framework OpenGL -o $@

EFFECTS := $(foreach name,effects glsl killrules looks materials presets text,src/core/$(name).cpp)
build/effects_test: tests/effects_test.cpp $(EFFECTS) $(RESHADE) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(EFFECTFLAGS) tests/effects_test.cpp $(EFFECTS) $(RESHADE) -o $@

EFFECTCANVAS := src/core/effectcanvas.cpp src/platform/macos/second_opengl.cpp src/platform/macos/picture_file.cpp
build/effectcanvas_test: tests/effectcanvas_test.cpp $(EFFECTCANVAS) $(EFFECTS) $(RESHADE) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(EFFECTFLAGS) tests/effectcanvas_test.cpp $(EFFECTCANVAS) $(EFFECTS) $(RESHADE) $(EFFECTLIBS) -o $@

CUTOUT := $(foreach name,cutout killrules layerpictures layers looks materials outputs presets text,src/core/$(name).cpp) $(FORMATS)
build/cutout_test: tests/cutout_test.cpp $(CUTOUT) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/cutout_test.cpp $(CUTOUT) -o $@

TAKE := $(foreach name,cutout encoder ffmpeg killrules layerpictures layers looks materials note outputs presets take text,src/core/$(name).cpp) src/platform/unix/locked_file.cpp $(FORMATS)
build/take_test: tests/take_test.cpp $(TAKE) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/take_test.cpp $(TAKE) -o $@

DRAWING := $(foreach name,blur cutout effectcanvas effectdrawing effects exposure framebuffer glsl killrules layers looks materials owners painting passes players presets quad shutter sum text variables,src/core/$(name).cpp) $(foreach name,class_table drawing picture_file rebind second_opengl,src/platform/macos/$(name).cpp) $(FORMATS)
build/drawing_test: tests/drawing_test.cpp $(DRAWING) $(RESHADE) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(EFFECTFLAGS) tests/drawing_test.cpp $(DRAWING) $(RESHADE) $(EFFECTLIBS) -o $@

CLEAN := $(foreach name,killfeed killrules mute players text,src/core/$(name).cpp)
build/clean_test: tests/clean_test.cpp $(CLEAN) $(HEADERS) Makefile
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/clean_test.cpp $(CLEAN) -o $@

build/fake_game: tests/fake_game.c Makefile
	@mkdir -p build
	$(CC) -arch x86_64 -Wall -Wextra tests/fake_game.c -o $@

PACKAGE := build/package/fragfx

CHECKS := check-core check-soundtrack check-campath check-flight check-camera check-control check-class-table check-clean check-formats check-layers check-looks check-blur check-shutter check-sum check-effects check-effectcanvas check-cutout check-take check-note check-render check-encoder check-launcher
check: $(CHECKS)

check-core:
	cargo test --quiet --locked --package fragfx-core
check-app: $(PACKAGE)/THIRD-PARTY-LICENSES.txt
	node --test tests/rules_test.ts
	cd app && npm run build
	cargo test --quiet --locked --package fragfx-app
check-soundtrack: build/soundtrack_test
	./build/soundtrack_test
check-campath: build/campath_test
	./build/campath_test
check-flight: build/flight_test
	./build/flight_test
check-camera: build/camera_test
	./build/camera_test
check-control: build/control_test
	./build/control_test
check-class-table: build/class_table_test.dylib
	./build/class_table_test.dylib
check-clean: build/clean_test
	./build/clean_test
check-formats: build/formats_test
	./build/formats_test
check-layers: build/layers_test
	./build/layers_test
check-looks: build/looks_test
	./build/looks_test
check-blur: build/blur_test
	./build/blur_test
check-shutter: build/shutter_test
	./build/shutter_test
check-sum: build/sum_test
	./build/sum_test
check-effects: build/effects_test
	./build/effects_test
check-effectcanvas: build/effectcanvas_test
	./build/effectcanvas_test
check-cutout: build/cutout_test
	./build/cutout_test
check-take: build/take_test
	AFX_FFMPEG="$$(command -v ffmpeg)" ./build/take_test
check-note: build/note_test
	./build/note_test
check-render: all build/fake_game
	python3 tests/render_test.py
check-encoder: build/encoder_test
	./tests/encoder_test.sh
check-launcher: all build/fake_game build/note_test
	./tests/launcher_test.sh

test: check check-app test-console test-drawing test-guard

test-console: build/console_test
	DYLD_LIBRARY_PATH="$(GAME_DIR)/bin/osx64" ./build/console_test
test-drawing: build/drawing_test
	DYLD_LIBRARY_PATH="$(GAME_DIR)/bin/osx64:$(GAME_DIR)/csgo/bin/osx64:$(GAME_DIR)/bin" ./build/drawing_test
test-guard: all
	GAME_DIR="$(GAME_DIR)" ./tests/guard_test.sh

CLI  := build/dist/fragfx-cli-$(VERSION)-macos.tar.gz
DMG  := build/dist/FragFX-$(VERSION)-macos.dmg
dist: $(CLI) $(DMG)

$(PACKAGE)/THIRD-PARTY-LICENSES.txt: build/fragfx build/libafx.dylib LICENSE licenses/licenses.py third_party/reshade/LICENSE.md app/node_modules
	rm -rf build/package
	mkdir -p $(PACKAGE)
	cp build/fragfx build/libafx.dylib LICENSE $(PACKAGE)
	codesign --force --sign - $(PACKAGE)/libafx.dylib $(PACKAGE)/fragfx
	python3 licenses/licenses.py $(RUST_TARGETS) > $@

$(CLI): $(PACKAGE)/THIRD-PARTY-LICENSES.txt
	@mkdir -p build/dist
	COPYFILE_DISABLE=1 tar -C build/package --no-xattrs -czf $@ fragfx

app/node_modules: app/package-lock.json
	cd app && npm ci --no-audit --no-fund
	touch $@

APP_FILES := $(shell find app ui crates/fragfx-app -type f -not -path '*/node_modules/*' -not -path '*/gen/*')
TAURI     := cd crates/fragfx-app && $(RELEASE_ENV) ../../app/node_modules/.bin/tauri build --ci --config '{"version":"$(VERSION)"}'
app: $(PACKAGE)/THIRD-PARTY-LICENSES.txt
	$(TAURI) --bundles app

$(DMG): $(PACKAGE)/THIRD-PARTY-LICENSES.txt $(APP_FILES) $(RUST)
	@mkdir -p build/dist
	$(TAURI) --bundles dmg --target universal-apple-darwin
	cp build/cargo/universal-apple-darwin/release/bundle/dmg/FragFX_$(VERSION)_universal.dmg $@

release:
	.github/release.sh all v$(VERSION)

clean:
	rm -rf build

.PHONY: all app check check-app $(CHECKS) test test-console test-drawing test-guard dist release clean
