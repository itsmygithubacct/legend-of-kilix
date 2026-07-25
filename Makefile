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

SOUND_GENERATOR_DIR ?= ../../python_sound_generator
AUDIO_MANIFEST := assets/audio/manifest.json
GRAPHICS_MANIFEST := assets/graphics/manifest.json
GRAPHICS_RUNTIME_INDEX := assets/graphics/runtime/index.json
CINEMATIC_INDEX := assets/graphics/cinematics/index.json
CONTENT_CATALOG := packaging/kilix-content.json
WORLD_SOURCE := content/world.json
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

GAME_SOURCES := src/main.c src/game.c src/save.c src/world.c src/generated_world.c \
	src/cinematic.c src/render.c src/assets.c src/audio.c src/terminal.c
GAME_OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(GAME_SOURCES))
TEST_OBJECTS := $(BUILD_DIR)/tests/test_game.o $(BUILD_DIR)/game.o \
	$(BUILD_DIR)/save.o \
	$(BUILD_DIR)/world.o $(BUILD_DIR)/generated_world.o \
	$(BUILD_DIR)/cinematic.o $(BUILD_DIR)/render.o $(BUILD_DIR)/assets.o \
	$(BUILD_DIR)/audio.o
DEPENDENCIES := $(GAME_OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d)

.PHONY: all audio clean graphics snapshot test test-deps verify-audio \
	verify-catalog verify-graphics verify-world world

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

$(BUILD_DIR)/%.o: src/%.c src/legend_of_kilix.h \
	$(KILIX_ASSETS_ROOT)/include/kilix_assets.h \
	$(KILIX_UI_ROOT)/include/kilix_ui.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world_top_down.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/world.o $(BUILD_DIR)/generated_world.o: \
	src/world.h src/generated_world.h

$(BUILD_DIR)/tests/%.o: tests/%.c src/legend_of_kilix.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/assets.o $(BUILD_DIR)/render.o: src/assets.h

$(GRAPHICS_RUNTIME_INDEX) $(CINEMATIC_INDEX):
	$(MAKE) graphics

$(GENERATED_WORLD): $(WORLD_SOURCE) tools/compile_world.py
	$(PYTHON) tools/compile_world.py $(WORLD_SOURCE) $(GENERATED_WORLD)

test: $(BIN) $(TEST_BIN)
	$(TEST_BIN)
	./$(BIN) --route-test
	./$(BIN) --smoke-test
	$(MAKE) verify-world
	$(MAKE) verify-catalog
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
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-graphics $(GRAPHICS_MANIFEST)

verify-catalog:
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-catalog $(CONTENT_CATALOG) $(BIN)

world:
	$(PYTHON) tools/compile_world.py $(WORLD_SOURCE) $(GENERATED_WORLD)

verify-world:
	$(PYTHON) tools/compile_world.py --check \
		$(WORLD_SOURCE) $(GENERATED_WORLD)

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
	./$(BIN) --snapshot $(BUILD_DIR)/skeleton.ppm

clean:
	rm -rf $(BUILD_DIR) $(BIN)

-include $(DEPENDENCIES)
