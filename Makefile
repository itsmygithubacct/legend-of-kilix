CC ?= cc
NM ?= nm
PYTHON ?= python3

.DEFAULT_GOAL := all

KILIX_GAME_KIT_DIR ?= third_party/kilix-game-kit
KILIX_GAME_KIT_ROOT := $(abspath $(KILIX_GAME_KIT_DIR))
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk

KILIX_TOP_DOWN_DIR ?= third_party/kilix-top-down-engine
include $(KILIX_TOP_DOWN_DIR)/mk/kilix-top-down.mk

KILIX_ASSETS_DIR ?= third_party/kilix-assets
include $(KILIX_ASSETS_DIR)/mk/kilix-assets.mk

KILIX_UI_DIR ?= third_party/kilix-ui
include $(KILIX_UI_DIR)/mk/kilix-ui.mk

SOUND_GENERATOR_DIR ?= ../../python_sound_generator
AUDIO_MANIFEST := assets/audio/manifest.json
GRAPHICS_MANIFEST := assets/graphics/manifest.json
GRAPHICS_RUNTIME_INDEX := assets/graphics/runtime/index.json

CPPFLAGS += -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L \
	$(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_TD_CPPFLAGS) \
	$(KILIX_ASSETS_CPPFLAGS) $(KILIX_UI_CPPFLAGS) -Isrc
WARNINGS := -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
	-Wstrict-prototypes -Wmissing-prototypes -Wformat=2
CFLAGS ?= -O2 -g
override CFLAGS += -std=c11 -pthread $(WARNINGS) -MMD -MP
LDLIBS := $(KILIX_ASSETS_LDLIBS) $(KILIX_GAME_KIT_LDLIBS)

BIN := legend-of-kilix
BUILD_DIR := build
TEST_BIN := $(BUILD_DIR)/test-game

GAME_SOURCES := src/main.c src/game.c src/render.c src/assets.c src/terminal.c
GAME_OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(GAME_SOURCES))
TEST_OBJECTS := $(BUILD_DIR)/tests/test_game.o $(BUILD_DIR)/game.o \
	$(BUILD_DIR)/render.o $(BUILD_DIR)/assets.o
DEPENDENCIES := $(GAME_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d)

.PHONY: all audio clean graphics snapshot test test-deps verify-audio \
	verify-graphics

all: $(BIN)

$(BIN): $(GAME_OBJECTS) $(GRAPHICS_RUNTIME_INDEX) $(KILIX_UI_LIB) \
	$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_GAME_KIT_LIB)
	$(CC) $(LDFLAGS) -o $@ $(GAME_OBJECTS) $(KILIX_UI_LIB) \
		$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_GAME_KIT_LIB) \
		$(LDLIBS)

$(TEST_BIN): $(TEST_OBJECTS) $(GRAPHICS_RUNTIME_INDEX) $(KILIX_UI_LIB) \
	$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_GAME_KIT_LIB)
	$(CC) $(LDFLAGS) -o $@ $(TEST_OBJECTS) $(KILIX_UI_LIB) \
		$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_GAME_KIT_LIB) \
		$(LDLIBS)

$(BUILD_DIR)/%.o: src/%.c src/legend_of_kilix.h \
	$(KILIX_ASSETS_ROOT)/include/kilix_assets.h \
	$(KILIX_UI_ROOT)/include/kilix_ui.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/tests/%.o: tests/%.c src/legend_of_kilix.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/assets.o $(BUILD_DIR)/render.o: src/assets.h

$(GRAPHICS_RUNTIME_INDEX):
	$(MAKE) graphics

test: $(BIN) $(TEST_BIN)
	$(TEST_BIN)
	$(PYTHON) -m json.tool content/world.json >/dev/null
	$(MAKE) verify-audio
	$(MAKE) verify-graphics
	tools/check-dependencies.sh
	NM=$(NM) tools/verify-link.sh $(BIN)

audio:
	$(PYTHON) tools/generate_audio.py \
		--generator-root "$(SOUND_GENERATOR_DIR)" --out assets/audio

verify-audio:
	$(PYTHON) tools/verify_audio.py $(AUDIO_MANIFEST)

graphics:
	$(PYTHON) tools/compile_graphics.py

verify-graphics:
	$(PYTHON) tools/verify_graphics.py $(GRAPHICS_MANIFEST)

test-deps:
	$(MAKE) -C $(KILIX_GAME_KIT_ROOT) test
	$(MAKE) -C $(KILIX_TOP_DOWN_ROOT) \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	$(MAKE) -C $(KILIX_ASSETS_ROOT) test
	$(MAKE) -C $(KILIX_UI_ROOT) \
		KILIX_TOP_DOWN_DIR="$(KILIX_TOP_DOWN_ROOT)" \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test

snapshot: $(BIN)
	@mkdir -p $(BUILD_DIR)
	./$(BIN) --snapshot $(BUILD_DIR)/skeleton.ppm

clean:
	rm -rf $(BUILD_DIR) $(BIN)

-include $(DEPENDENCIES)
