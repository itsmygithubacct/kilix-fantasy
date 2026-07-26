CC ?= cc
PYTHON ?= python3
NM ?= nm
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

KILIX_STORY_DIR ?= third_party/kilix-story
include $(KILIX_STORY_DIR)/mk/kilix-story.mk

KILIX_CONTENT_DIR ?= third_party/kilix-content
KILIX_GAME_TOOLS_DIR ?= third_party/kilix-game-tools
KILIX_GAME_TOOLS_ROOT := $(abspath $(KILIX_GAME_TOOLS_DIR))
KILIX_GAME_TOOLS_PYTHONPATH := $(KILIX_GAME_TOOLS_ROOT)/src:$(abspath $(KILIX_CONTENT_DIR))/src
SOUND_GENERATOR_DIR ?= ../../python_sound_generator

override CPPFLAGS += -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L \
	-Ibuild $(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_TD_CPPFLAGS) \
	$(KILIX_WORLD_CPPFLAGS) $(KILIX_ASSETS_CPPFLAGS) \
	$(KILIX_UI_CPPFLAGS) $(KILIX_STORY_CPPFLAGS)
CFLAGS ?= -O2 -g -std=c11 -Wall -Wextra -Wpedantic
LDLIBS := $(KILIX_ASSETS_LDLIBS) $(KILIX_WORLD_LDLIBS) \
	$(KILIX_GAME_KIT_LDLIBS)
STRICT_CFLAGS := -O2 -g -std=c11 -Wall -Wextra -Wpedantic -Werror \
	-Wconversion -Wsign-conversion -Wshadow -Wformat=2
SANITIZE_CFLAGS := -O1 -g -std=c11 -Wall -Wextra -Wpedantic \
	-fsanitize=address,undefined -fno-omit-frame-pointer

BIN := kilix-fantasy
RELEASE_VERSION := 0.8.0
SRC := src/main.c src/input.c src/game.c src/render.c src/audio.c src/graphics.c \
	src/cinematics.c src/profile.c src/telemetry.c src/localization.c \
	src/performance.c src/production.c
OBJ := $(patsubst src/%.c,build/%.o,$(SRC))
CAMPAIGN_SOURCE := content/campaign.json
CAMPAIGN_COMPILER := tools/compile_campaign.py
CAMPAIGN_HEADER := build/generated_campaign.h
COMPILER_NEGATIVE_CORPUS := tests/fixtures/compiler-negative.json
COMPILER_NEGATIVE_VALIDATOR := tools/validate_compiler_negative.py
PROFILE_MANIFEST := content/profiles.json
RULES_MANIFEST := content/rules.json
SCALE_MANIFEST := content/scale.json
RELEASE_CLEAN_POLICY := content/release-clean.json
RELEASE_CLEAN_VALIDATOR := tools/validate_release_clean.py
PROFILE_VALIDATOR := tools/validate_profiles.py
WORLD_GRAPH_VALIDATOR := tools/validate_world_graph.py
SCALE_VALIDATOR := tools/validate_content_scale.py
CINEMATIC_INDEX := assets/graphics/cinematics/index.json
CINEMATIC_LOCALE := content/locales/en-US/cinematics.json
CINEMATIC_DERIVATIVES := assets/graphics/cinematics/derivatives.json
CINEMATIC_COMPILER := tools/compile_cinematics.py
CINEMATIC_HEADER := build/generated_cinematics.h
LOCALIZATION_LOCALE := content/locales/en-US/game.json
LOCALIZATION_COMPILER := tools/compile_localization.py
LOCALIZATION_HEADER := build/generated_localization.h
RELEASE_DIR := dist

AUDIO_PROVIDER := rpg
AUDIO_STYLE_FLAG := --theme
AUDIO_STYLE := fantasy
AUDIO_CHECK_CUE := encounter
AUDIO_FOLEY_MIX ?= 0.35
AUDIO_OUTPUT_DIR := assets/audio/core/$(AUDIO_STYLE)
AUDIO_MANIFEST := $(AUDIO_OUTPUT_DIR)/manifest.json
AUDIO_LEDGER := assets/audio/source-provenance.json
MUSIC_GENERATOR := tools/generate_music.py
GRAPHICS_MANIFEST := assets/graphics/manifest.json
ENEMY_ATLAS_TOOL := tools/repack_enemy_atlas.py

all: $(BIN)

$(BIN): $(OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
	$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

build/%.o: src/%.c src/game.h src/input.h src/localization.h src/production.h \
	$(KILIX_TD_PUBLIC_HEADERS) \
	$(KILIX_ASSETS_ROOT)/include/kilix_assets.h \
	$(KILIX_UI_ROOT)/include/kilix_ui.h \
	$(KILIX_STORY_ROOT)/include/kilix_story.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world_top_down.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

build/game.o: $(CAMPAIGN_HEADER)
build/cinematics.o: $(CINEMATIC_HEADER)
build/localization.o: $(LOCALIZATION_HEADER)

$(CAMPAIGN_HEADER): $(CAMPAIGN_SOURCE) $(CAMPAIGN_COMPILER) \
		$(CINEMATIC_INDEX) $(RULES_MANIFEST) $(LOCALIZATION_LOCALE) \
		$(LOCALIZATION_COMPILER) | build
	$(PYTHON) $(CAMPAIGN_COMPILER) \
		--cinematic-index $(CINEMATIC_INDEX) \
		--rules $(RULES_MANIFEST) --locale $(LOCALIZATION_LOCALE) \
		$(CAMPAIGN_SOURCE) $@

$(CINEMATIC_HEADER): $(CINEMATIC_INDEX) $(CINEMATIC_LOCALE) \
		$(CINEMATIC_DERIVATIVES) $(CINEMATIC_COMPILER) | build
	$(PYTHON) $(CINEMATIC_COMPILER) $(CINEMATIC_INDEX) \
		$(CINEMATIC_LOCALE) $(CINEMATIC_DERIVATIVES) $@

$(LOCALIZATION_HEADER): $(CAMPAIGN_SOURCE) $(RULES_MANIFEST) \
		$(LOCALIZATION_LOCALE) $(LOCALIZATION_COMPILER) | build
	$(PYTHON) $(LOCALIZATION_COMPILER) $(CAMPAIGN_SOURCE) \
		$(RULES_MANIFEST) $(LOCALIZATION_LOCALE) $@

build:
	mkdir -p $@

test: $(BIN) test-headless test-content test-audio test-graphics \
	test-release-clean test-link

test-headless: $(BIN) | build
	./$(BIN) --selftest
	./$(BIN) --campaign-test
	./$(BIN) --campaign-route-test
	./$(BIN) --field-guide-test
	./$(BIN) --special-sequence-test
	./$(BIN) --battle-reward-test
	./$(BIN) --battle-explanation-test
	./$(BIN) --protected-goods-test
	./$(BIN) --row-rules-test
	./$(BIN) --equipment-eligibility-test
	./$(BIN) --action-lifecycle-test
	./$(BIN) --resolution-priority-test
	./$(BIN) --enemy-ai-test
	./$(BIN) --cadence-test
	./$(BIN) --battle-speed-test
	./$(BIN) --battle-settings-test
	./$(BIN) --settings-test
	./$(BIN) --save-boundary-test
	mkdir -p build/save-system-test
	./$(BIN) --save-system-test \
		"$(abspath build/save-system-test)"
	mkdir -p build/event-boundary-test
	./$(BIN) --event-boundary-test \
		"$(abspath build/event-boundary-test)"
	./$(BIN) --magic-contract-test
	./$(BIN) --event-state-test
	./$(BIN) --world-transform-test
	./$(BIN) --interior-test
	./$(BIN) --dungeon-kit-test
	./$(BIN) --town-service-test
	./$(BIN) --encounter-kit-test
	./$(BIN) --boss-catalog-test
	./$(BIN) --character-story-test
	./$(BIN) --optional-world-test
	./$(BIN) --air-travel-test
	./$(BIN) --localization-test
	./$(BIN) --performance-test
	mkdir -p build/production-test
	./$(BIN) --production-test \
		"$(abspath build/production-test)"
	./$(BIN) --soak-test
	./$(BIN) --party-information-test
	./$(BIN) --loadout-safety-test
	./$(BIN) --input-test
	./$(BIN) --controls-check controls.cfg
	./$(BIN) --telemetry-test build/telemetry.json
	./$(BIN) --render-test build/skeleton.ppm
	./$(BIN) --localization-render-test build/localization.ppm
	./$(BIN) --cinematic-render-test build/cinematic.ppm
	mkdir -p build/state-test
	./$(BIN) --save-test "$(abspath build/state-test)"
	./$(BIN) --fixture-test tests/fixtures
	./$(BIN) --audio-test
	./$(BIN) --audio-state-test
	./$(BIN) --graphics-test

test-content: test-profiles test-world-graph test-scale test-compiler-negative
	$(PYTHON) $(CAMPAIGN_COMPILER) --check-only \
		--cinematic-index $(CINEMATIC_INDEX) \
		--rules $(RULES_MANIFEST) --locale $(LOCALIZATION_LOCALE) \
		$(CAMPAIGN_SOURCE)
	$(PYTHON) $(CINEMATIC_COMPILER) $(CINEMATIC_INDEX) \
		$(CINEMATIC_LOCALE) $(CINEMATIC_DERIVATIVES) --check-only
	$(PYTHON) $(LOCALIZATION_COMPILER) $(CAMPAIGN_SOURCE) \
		$(RULES_MANIFEST) $(LOCALIZATION_LOCALE) --check-only
	$(PYTHON) -m unittest discover -s tests -p 'test_*.py' -v
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-catalog packaging/kilix-content.json $(BIN)

test-compiler-negative:
	$(PYTHON) $(COMPILER_NEGATIVE_VALIDATOR) \
		$(COMPILER_NEGATIVE_CORPUS)

test-profiles:
	$(PYTHON) $(PROFILE_VALIDATOR) $(PROFILE_MANIFEST) $(RULES_MANIFEST) \
		--campaign $(CAMPAIGN_SOURCE) --game-header src/game.h \
		--game-source src/game.c

test-world-graph:
	$(PYTHON) $(WORLD_GRAPH_VALIDATOR) $(CAMPAIGN_SOURCE)

test-scale:
	$(PYTHON) $(SCALE_VALIDATOR) $(SCALE_MANIFEST) \
		$(CAMPAIGN_SOURCE) $(RULES_MANIFEST)

test-audio:
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-audio $(AUDIO_MANIFEST) $(AUDIO_LEDGER)

test-graphics:
	$(PYTHON) $(ENEMY_ATLAS_TOOL)
	$(PYTHON) $(CINEMATIC_COMPILER) $(CINEMATIC_INDEX) \
		$(CINEMATIC_LOCALE) $(CINEMATIC_DERIVATIVES) --check-only
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-graphics $(GRAPHICS_MANIFEST)

test-release-clean:
	$(PYTHON) $(RELEASE_CLEAN_VALIDATOR) $(RELEASE_CLEAN_POLICY) \
		--source-root .

cinematic-assets:
	test -n "$(CINEMATIC_SOURCE_INDEX)"
	test -n "$(CINEMATIC_SOURCE_ROOT)"
	$(PYTHON) tools/build_cinematic_assets.py \
		--source-index "$(CINEMATIC_SOURCE_INDEX)" \
		--source-root "$(CINEMATIC_SOURCE_ROOT)" \
		--output-root assets/graphics/cinematics

enemy-atlas:
	$(PYTHON) $(ENEMY_ATLAS_TOOL) --write

test-link: $(BIN)
	NM=$(NM) tools/verify_shared_link.sh ./$(BIN)

audio-check:
	test -d "$(SOUND_GENERATOR_DIR)/python_sound_generator"
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) info $(AUDIO_CHECK_CUE) \
		$(AUDIO_STYLE_FLAG) $(AUDIO_STYLE) >/dev/null
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) sources >/dev/null
	$(PYTHON) $(MUSIC_GENERATOR) \
		--generator-root "$(SOUND_GENERATOR_DIR)" \
		--manifest "$(AUDIO_MANIFEST)" \
		--audio-root "$(AUDIO_OUTPUT_DIR)" --check
	@echo "PASS: $(AUDIO_PROVIDER) audio provider ($(AUDIO_STYLE))"

audio:
	test -d "$(SOUND_GENERATOR_DIR)/python_sound_generator"
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) pack core $(AUDIO_STYLE_FLAG) $(AUDIO_STYLE) \
		--foley-mix $(AUDIO_FOLEY_MIX) --out assets/audio
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) sources --json > $(AUDIO_LEDGER)
	$(PYTHON) $(MUSIC_GENERATOR) \
		--generator-root "$(SOUND_GENERATOR_DIR)" \
		--manifest "$(AUDIO_MANIFEST)" \
		--audio-root "$(AUDIO_OUTPUT_DIR)"

music:
	test -d "$(SOUND_GENERATOR_DIR)/python_sound_generator"
	$(PYTHON) $(MUSIC_GENERATOR) \
		--generator-root "$(SOUND_GENERATOR_DIR)" \
		--manifest "$(AUDIO_MANIFEST)" \
		--audio-root "$(AUDIO_OUTPUT_DIR)"

test-shared:
	$(MAKE) -C $(KILIX_GAME_KIT_ROOT) test
	$(MAKE) -C $(KILIX_TOP_DOWN_ROOT) \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	$(MAKE) -C $(KILIX_WORLD_ROOT) test
	$(MAKE) -C $(KILIX_ASSETS_ROOT) test
	$(MAKE) -C $(KILIX_UI_ROOT) \
		KILIX_TOP_DOWN_DIR="$(KILIX_TOP_DOWN_ROOT)" \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	$(MAKE) -C $(KILIX_STORY_ROOT) test
	$(MAKE) -C $(KILIX_GAME_TOOLS_ROOT) test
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
	$(MAKE) clean
	$(MAKE) test
	$(MAKE) test-shared
	$(MAKE) test-clang
	$(MAKE) sanitize
	$(MAKE) clean
	$(MAKE) all
	$(MAKE) test-package

authoring-gate: release-gate audio-check

package: all test-graphics test-profiles test-scale test-release-clean
	$(PYTHON) tools/package_release.py --binary $(BIN) \
		--campaign $(CAMPAIGN_SOURCE) --profiles $(PROFILE_MANIFEST) \
		--rules $(RULES_MANIFEST) --scale $(SCALE_MANIFEST) \
		--release-policy $(RELEASE_CLEAN_POLICY) \
		--output $(RELEASE_DIR)

test-package: package
	$(PYTHON) tools/verify_package.py \
		$(RELEASE_DIR)/kilix-fantasy-$(RELEASE_VERSION)-linux-$$(uname -m).zip
	$(PYTHON) tools/test_package_rejection.py \
		$(RELEASE_DIR)/kilix-fantasy-$(RELEASE_VERSION)-linux-$$(uname -m).zip
	$(PYTHON) tools/test_package_reproducible.py --binary $(BIN) \
		--campaign $(CAMPAIGN_SOURCE) --profiles $(PROFILE_MANIFEST) \
		--rules $(RULES_MANIFEST) --scale $(SCALE_MANIFEST) \
		--release-policy $(RELEASE_CLEAN_POLICY)
	$(PYTHON) $(RELEASE_CLEAN_VALIDATOR) $(RELEASE_CLEAN_POLICY) \
		--source-root . \
		--archive \
		$(RELEASE_DIR)/kilix-fantasy-$(RELEASE_VERSION)-linux-$$(uname -m).zip
	$(PYTHON) tools/test_release_clean_rejection.py \
		$(RELEASE_DIR)/kilix-fantasy-$(RELEASE_VERSION)-linux-$$(uname -m).zip
	$(PYTHON) tools/test_package_runtime.py \
		$(RELEASE_DIR)/kilix-fantasy-$(RELEASE_VERSION)-linux-$$(uname -m).zip

clean:
	$(RM) -r build $(BIN) $(RELEASE_DIR)

.PHONY: all test test-headless test-content test-profiles test-world-graph \
	test-scale test-compiler-negative test-audio test-graphics enemy-atlas \
	test-release-clean test-link audio music \
	audio-check test-shared test-clang sanitize release-gate package clean

.PHONY: authoring-gate cinematic-assets test-package
