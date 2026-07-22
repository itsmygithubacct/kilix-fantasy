CC ?= cc
PYTHON ?= python3
NM ?= nm
.DEFAULT_GOAL := all

KILIX_GAME_KIT_DIR ?= third_party/kilix-game-kit
KILIX_GAME_KIT_ROOT := $(abspath $(KILIX_GAME_KIT_DIR))
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk

KILIX_TOP_DOWN_DIR ?= third_party/kilix-top-down-engine
include $(KILIX_TOP_DOWN_DIR)/mk/kilix-top-down.mk

KILIX_CONTENT_DIR ?= third_party/kilix-content
SOUND_GENERATOR_DIR ?= ../../python_sound_generator

override CPPFLAGS += -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L \
	$(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_TD_CPPFLAGS)
CFLAGS ?= -O2 -g -std=c11 -Wall -Wextra -Wpedantic
LDLIBS := $(KILIX_GAME_KIT_LDLIBS)
STRICT_CFLAGS := -O2 -g -std=c11 -Wall -Wextra -Wpedantic -Werror \
	-Wconversion -Wsign-conversion -Wshadow -Wformat=2
SANITIZE_CFLAGS := -O1 -g -std=c11 -Wall -Wextra -Wpedantic \
	-fsanitize=address,undefined -fno-omit-frame-pointer

BIN := kilix-fantasy
SRC := src/main.c src/game.c src/render.c src/audio.c src/profile.c
OBJ := $(patsubst src/%.c,build/%.o,$(SRC))

AUDIO_PROVIDER := rpg
AUDIO_STYLE_FLAG := --theme
AUDIO_STYLE := fantasy
AUDIO_CHECK_CUE := encounter
AUDIO_FOLEY_MIX ?= 0.35
AUDIO_OUTPUT_DIR := assets/audio/core/$(AUDIO_STYLE)
AUDIO_MANIFEST := $(AUDIO_OUTPUT_DIR)/manifest.json
AUDIO_LEDGER := assets/audio/source-provenance.json

all: $(BIN)

$(BIN): $(OBJ) $(KILIX_TD_LIBS) $(KILIX_GAME_KIT_LIB)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(KILIX_TD_LIBS) \
		$(KILIX_GAME_KIT_LIB) $(LDLIBS)

build/%.o: src/%.c src/game.h $(KILIX_TD_PUBLIC_HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p $@

test: $(BIN) test-headless test-content test-audio test-link

test-headless: $(BIN) | build
	./$(BIN) --selftest
	./$(BIN) --render-test build/skeleton.ppm
	mkdir -p build/state-test
	./$(BIN) --save-test "$(abspath build/state-test)"
	./$(BIN) --audio-test

test-content:
	PYTHONPATH="$(KILIX_CONTENT_DIR)/src" $(PYTHON) \
		tools/validate_catalog.py packaging/kilix-content.json $(BIN)

test-audio:
	$(PYTHON) tools/validate_audio.py $(AUDIO_MANIFEST) $(AUDIO_LEDGER)

test-link: $(BIN)
	NM=$(NM) tools/verify_shared_link.sh ./$(BIN)

audio-check:
	test -d "$(SOUND_GENERATOR_DIR)/python_sound_generator"
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) info $(AUDIO_CHECK_CUE) \
		$(AUDIO_STYLE_FLAG) $(AUDIO_STYLE) >/dev/null
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) sources >/dev/null
	@echo "PASS: $(AUDIO_PROVIDER) audio provider ($(AUDIO_STYLE))"

audio:
	test -d "$(SOUND_GENERATOR_DIR)/python_sound_generator"
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) pack core $(AUDIO_STYLE_FLAG) $(AUDIO_STYLE) \
		--foley-mix $(AUDIO_FOLEY_MIX) --out assets/audio
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) sources --json > $(AUDIO_LEDGER)

test-shared:
	$(MAKE) -C $(KILIX_GAME_KIT_ROOT) test
	$(MAKE) -C $(KILIX_TOP_DOWN_ROOT) \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	cd $(KILIX_CONTENT_DIR) && $(PYTHON) -m unittest discover -s tests -v

test-clang:
	$(MAKE) clean
	$(MAKE) test CC=clang CFLAGS="$(STRICT_CFLAGS)"

sanitize:
	$(MAKE) clean
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1 \
		$(MAKE) test CC=clang CFLAGS="$(SANITIZE_CFLAGS)"

release-gate:
	$(MAKE) test
	$(MAKE) audio-check
	$(MAKE) test-shared
	$(MAKE) test-clang
	$(MAKE) sanitize
	$(MAKE) clean
	$(MAKE) all

clean:
	$(RM) -r build $(BIN)

.PHONY: all test test-headless test-content test-audio test-link audio audio-check \
	test-shared test-clang sanitize release-gate clean
