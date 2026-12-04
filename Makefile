CC ?= cc
NM ?= nm
PYTHON ?= python3

.DEFAULT_GOAL := all

KILIX_GAME_KIT_DIR ?= third_party/kilix-game-kit
KILIX_GAME_KIT_ROOT := $(abspath $(KILIX_GAME_KIT_DIR))
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk

KILIX_TOP_DOWN_DIR ?= third_party/kilix-top-down-engine
include $(KILIX_TOP_DOWN_DIR)/mk/kilix-top-down.mk

KILIX_WORLD_DIR ?= third_party/kilix-world
include $(KILIX_WORLD_DIR)/mk/kilix-world.mk

KILIX_ASSETS_DIR ?= third_party/kilix-assets
include $(KILIX_ASSETS_DIR)/mk/kilix-assets.mk

KILIX_UI_DIR ?= third_party/kilix-ui
include $(KILIX_UI_DIR)/mk/kilix-ui.mk

KILIX_CONTENT_DIR ?= third_party/kilix-content
KILIX_GAME_TOOLS_DIR ?= third_party/kilix-game-tools
KILIX_GAME_TOOLS_ROOT := $(abspath $(KILIX_GAME_TOOLS_DIR))
KILIX_GAME_TOOLS_PYTHONPATH := $(KILIX_GAME_TOOLS_ROOT)/src:$(abspath $(KILIX_CONTENT_DIR))/src

SOUND_GENERATOR_DIR ?= ../../kilix-apps/python-sound-generator
AUDIO_MANIFEST := assets/audio/manifest.json
GRAPHICS_MANIFEST := assets/graphics/manifest.json
GRAPHICS_RUNTIME_INDEX := assets/graphics/runtime/index.json
CINEMATIC_INDEX := assets/graphics/cinematics/index.json
CONTENT_CATALOG := packaging/kilix-content.json
WORLD_SOURCE := content/world.json
WORLD_SLICE := content/vertical_slice.json
CAMPAIGN_BUILDER := tools/build_campaign.py
ROOM_AUTHOR := tools/author_rooms.py
GENERATED_WORLD := src/generated_world.c

CPPFLAGS += -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L \
	$(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_TD_CPPFLAGS) \
	$(KILIX_WORLD_CPPFLAGS) $(KILIX_ASSETS_CPPFLAGS) \
	$(KILIX_UI_CPPFLAGS) -Isrc
WARNINGS := -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
	-Wstrict-prototypes -Wmissing-prototypes -Wformat=2
CFLAGS ?= -O2 -g
override CFLAGS += -std=c11 -pthread $(WARNINGS) -MMD -MP
LDLIBS := $(KILIX_ASSETS_LDLIBS) $(KILIX_WORLD_LDLIBS) \
	$(KILIX_GAME_KIT_LDLIBS)

BIN := legend-of-kilix
BUILD_DIR := build
TEST_BIN := $(BUILD_DIR)/test-game
OVERHAUL_TEST_BIN := $(BUILD_DIR)/test-overhaul

GAME_SOURCES := src/main.c src/game.c src/save.c src/world.c src/generated_world.c \
	src/cinematic.c src/render.c src/assets.c src/audio.c src/terminal.c \
	src/settings.c src/shell.c src/fx.c src/render_ui.c \
	src/demo.c src/app.c src/showcase.c
GAME_OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(GAME_SOURCES))
TEST_OBJECTS := $(BUILD_DIR)/tests/test_game.o $(BUILD_DIR)/game.o \
	$(BUILD_DIR)/save.o \
	$(BUILD_DIR)/world.o $(BUILD_DIR)/generated_world.o \
	$(BUILD_DIR)/cinematic.o $(BUILD_DIR)/render.o $(BUILD_DIR)/assets.o \
	$(BUILD_DIR)/audio.o $(BUILD_DIR)/settings.o \
	$(BUILD_DIR)/shell.o $(BUILD_DIR)/fx.o $(BUILD_DIR)/render_ui.o \
	$(BUILD_DIR)/demo.o $(BUILD_DIR)/showcase.o
OVERHAUL_TEST_OBJECTS := $(BUILD_DIR)/tests/test_overhaul.o \
	$(filter-out $(BUILD_DIR)/tests/test_game.o,$(TEST_OBJECTS)) \
	$(BUILD_DIR)/terminal.o
DEPENDENCIES := $(GAME_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d)

.PHONY: all audio clean compiler-check graphics performance release \
	release-audit sanitize snapshot test test-deps test-mouse test-top-down \
	verify-audio verify-catalog verify-graphics verify-scanner-bytes \
	verify-world world

all: $(BIN)

$(BIN): $(GAME_OBJECTS) $(GRAPHICS_MANIFEST) $(CINEMATIC_INDEX) \
	$(KILIX_UI_LIB) \
	$(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) \
	$(KILIX_GAME_KIT_LIB)
	$(CC) $(LDFLAGS) -o $@ $(GAME_OBJECTS) $(KILIX_UI_LIB) \
		$(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) \
		$(KILIX_GAME_KIT_LIB) \
		$(LDLIBS)

$(TEST_BIN): $(TEST_OBJECTS) $(GRAPHICS_MANIFEST) $(CINEMATIC_INDEX) \
	$(KILIX_UI_LIB) \
	$(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) \
	$(KILIX_GAME_KIT_LIB)
	$(CC) $(LDFLAGS) -o $@ $(TEST_OBJECTS) $(KILIX_UI_LIB) \
		$(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) \
		$(KILIX_GAME_KIT_LIB) \
		$(LDLIBS)

$(OVERHAUL_TEST_BIN): $(OVERHAUL_TEST_OBJECTS) $(GRAPHICS_MANIFEST) \
	$(CINEMATIC_INDEX) $(KILIX_UI_LIB) \
	$(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) \
	$(KILIX_GAME_KIT_LIB)
	$(CC) $(LDFLAGS) -o $@ $(OVERHAUL_TEST_OBJECTS) $(KILIX_UI_LIB) \
		$(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) \
		$(KILIX_GAME_KIT_LIB) \
		$(LDLIBS)

$(BUILD_DIR)/%.o: src/%.c src/legend_of_kilix.h src/settings.h src/shell.h src/fx.h src/demo.h src/app.h src/showcase.h \
	$(KILIX_ASSETS_ROOT)/include/kilix_assets.h \
	$(KILIX_UI_ROOT)/include/kilix_ui.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world_top_down.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/world.o $(BUILD_DIR)/generated_world.o: \
	src/world.h src/generated_world.h

$(BUILD_DIR)/tests/%.o: tests/%.c src/legend_of_kilix.h src/settings.h \
	src/shell.h src/fx.h src/demo.h src/showcase.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/assets.o $(BUILD_DIR)/render.o $(BUILD_DIR)/render_ui.o: \
	src/assets.h src/render_internal.h

$(GRAPHICS_RUNTIME_INDEX) $(CINEMATIC_INDEX):
	$(MAKE) graphics

$(WORLD_SOURCE): $(WORLD_SLICE) $(CAMPAIGN_BUILDER) $(ROOM_AUTHOR)
	$(PYTHON) $(CAMPAIGN_BUILDER) $(WORLD_SLICE) $(WORLD_SOURCE)

$(GENERATED_WORLD): $(WORLD_SOURCE) tools/compile_world.py
	$(PYTHON) tools/compile_world.py $(WORLD_SOURCE) $(GENERATED_WORLD)

test: $(BIN) $(TEST_BIN) $(OVERHAUL_TEST_BIN)
	$(TEST_BIN)
	$(OVERHAUL_TEST_BIN)
	./$(BIN) --selftest
	./$(BIN) --route-test
	./$(BIN) --layout-test
	./$(BIN) --smoke-test
	$(MAKE) verify-world
	$(MAKE) verify-catalog
	$(MAKE) verify-audio
	$(MAKE) verify-graphics
	$(MAKE) release-audit
	$(MAKE) verify-scanner-bytes
	tools/check-dependencies.sh
	NM=$(NM) tools/verify-link.sh $(BIN)
	$(MAKE) test-mouse

test-mouse: $(BIN)
	$(PYTHON) tests/mouse_pty_test.py ./$(BIN)

audio:
	$(PYTHON) tools/generate_audio.py \
		--generator-root "$(SOUND_GENERATOR_DIR)" --out assets/audio

verify-audio:
	$(PYTHON) tools/verify_audio.py $(AUDIO_MANIFEST)

graphics:
	$(PYTHON) tools/compile_graphics.py

verify-scanner-bytes:
	$(PYTHON) tools/scanner_safe.py check

verify-graphics:
	$(PYTHON) tools/verify_graphics.py $(GRAPHICS_MANIFEST)
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-graphics $(GRAPHICS_MANIFEST)

verify-catalog:
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-catalog $(CONTENT_CATALOG) $(BIN)

world:
	$(PYTHON) $(CAMPAIGN_BUILDER) $(WORLD_SLICE) $(WORLD_SOURCE)
	$(PYTHON) tools/compile_world.py $(WORLD_SOURCE) $(GENERATED_WORLD)

verify-world:
	$(PYTHON) $(CAMPAIGN_BUILDER) --check \
		$(WORLD_SLICE) $(WORLD_SOURCE)
	$(PYTHON) tools/compile_world.py --check \
		$(WORLD_SOURCE) $(GENERATED_WORLD)

release-audit:
	$(PYTHON) tools/release_audit.py

performance: $(BIN)
	./$(BIN) --performance-test

sanitize:
	$(MAKE) BUILD_DIR=build-sanitize \
		BIN=build-sanitize/legend-of-kilix clean
	$(MAKE) BUILD_DIR=build-sanitize \
		BIN=build-sanitize/legend-of-kilix \
		CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" \
		LDFLAGS="-fsanitize=address,undefined" \
		build-sanitize/test-game build-sanitize/test-overhaul \
		build-sanitize/legend-of-kilix
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		build-sanitize/test-game
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		build-sanitize/legend-of-kilix --route-test
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		build-sanitize/legend-of-kilix --smoke-test
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		build-sanitize/legend-of-kilix --cinematic-test
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		build-sanitize/test-overhaul
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		build-sanitize/legend-of-kilix --selftest

compiler-check:
	$(MAKE) BUILD_DIR=build-clang \
		BIN=build-clang/legend-of-kilix clean
	$(MAKE) CC=clang BUILD_DIR=build-clang \
		BIN=build-clang/legend-of-kilix \
		CFLAGS="-O2 -g -Werror" \
		build-clang/test-game build-clang/legend-of-kilix
	build-clang/test-game

release:
	$(MAKE) test
	$(MAKE) test-top-down
	$(MAKE) sanitize
	$(MAKE) compiler-check
	$(MAKE) performance

test-top-down:
	$(MAKE) -C $(KILIX_TOP_DOWN_ROOT) \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test

test-deps:
	$(MAKE) -C $(KILIX_GAME_KIT_ROOT) test
	$(MAKE) -C $(KILIX_TOP_DOWN_ROOT) \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	$(MAKE) -C $(KILIX_WORLD_ROOT) test
	$(MAKE) -C $(KILIX_ASSETS_ROOT) test
	$(MAKE) -C $(KILIX_UI_ROOT) \
		KILIX_TOP_DOWN_DIR="$(KILIX_TOP_DOWN_ROOT)" \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	cd $(KILIX_CONTENT_DIR) && $(PYTHON) -m unittest discover -s tests -v
	$(MAKE) -C $(KILIX_GAME_TOOLS_ROOT) test

snapshot: $(BIN)
	@mkdir -p $(BUILD_DIR)
	./$(BIN) --snapshot $(BUILD_DIR)/campaign.ppm

clean:
	rm -rf $(BUILD_DIR) $(BIN)

-include $(DEPENDENCIES)
