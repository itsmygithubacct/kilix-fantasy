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
SOUND_GENERATOR_DIR ?= ../../kilix-apps/python-sound-generator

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
RELEASE_VERSION := 0.9.0
SRC := src/main.c src/input.c src/game.c src/story_state.c src/field_guide.c \
	src/save_system.c src/render.c src/crossings.c src/audio.c src/graphics.c \
	src/cinematics.c src/profile.c src/telemetry.c src/localization.c \
	src/performance.c src/production.c src/title.c
OBJ := $(patsubst src/%.c,build/%.o,$(SRC))
DEP := $(OBJ:.o=.d)
CAMPAIGN_SOURCE := content/campaign.json
CAMPAIGN_COMPILER := tools/compile_campaign.py
CAMPAIGN_HEADER := build/generated_campaign.h
FIELD_MAP_SOURCE := content/field_maps.json
FIELD_MAP_COMPILER := tools/compile_field_maps.py
FIELD_MAP_HEADER := build/generated_field_maps.h
COMPILER_NEGATIVE_CORPUS := tests/fixtures/compiler-negative.json
COMPILER_NEGATIVE_VALIDATOR := tools/validate_compiler_negative.py
PROFILE_MANIFEST := content/profiles.json
RULES_MANIFEST := content/rules.json
SCALE_MANIFEST := content/scale.json
RELEASE_CLEAN_POLICY := content/release-clean.json
RENDER_GOLDEN_LEDGER := content/render-goldens.json
RELEASE_CLEAN_VALIDATOR := tools/validate_release_clean.py
PROFILE_VALIDATOR := tools/validate_profiles.py
WORLD_GRAPH_VALIDATOR := tools/validate_world_graph.py
SCALE_VALIDATOR := tools/validate_content_scale.py
RENDER_GOLDEN_VALIDATOR := tools/validate_render_goldens.py
RENDER_GOLDEN_BUILDER := tools/build_render_goldens.py
PROVING_SLICE_DIR := build/proving-slice
RENDER_GOLDEN_DIR := build/goldens/v1
CINEMATIC_INDEX := assets/graphics/cinematics/index.json
CINEMATIC_LOCALE := content/locales/en-US/cinematics.json
CINEMATIC_DERIVATIVES := assets/graphics/cinematics/derivatives.json
CINEMATIC_COMPILER := tools/compile_cinematics.py
CINEMATIC_HEADER := build/generated_cinematics.h
NATIVE_CINEMATIC_SOURCE := assets/graphics/cinematics/native-scenes.json
NATIVE_CINEMATIC_COMPILER := tools/compile_native_cinematics.py
NATIVE_CINEMATIC_HEADER := build/generated_native_cinematics.h
LOCALIZATION_LOCALE := content/locales/en-US/game.json
LOCALIZATION_COMPILER := tools/compile_localization.py
LOCALIZATION_HEADER := build/generated_localization.h
RELEASE_DIR := dist

AUDIO_PROVIDER := rpg
AUDIO_STYLE_FLAG := --theme
AUDIO_STYLE := fantasy
AUDIO_CHECK_CUE := encounter
AUDIO_FOLEY_MIX ?= 0.92
AUDIO_OUTPUT_DIR := assets/audio/core/$(AUDIO_STYLE)
AUDIO_MANIFEST := $(AUDIO_OUTPUT_DIR)/manifest.json
AUDIO_LEDGER := assets/audio/source-provenance.json
MUSIC_GENERATOR := tools/generate_music.py
GRAPHICS_MANIFEST := assets/graphics/manifest.json
CHARACTER_ATLAS_TOOL := tools/repack_character_atlases.py
UI_ATLAS_TOOL := tools/repack_ui_atlases.py
BACKDROP_TOOL := tools/repack_backdrops.py
NATIVE_GRAPHICS_VALIDATOR := tools/validate_native_graphics.py
ENVIRONMENT_ATLAS_TOOL := tools/repack_environment_atlas.py
ENEMY_ATLAS_TOOL := tools/repack_enemy_atlas.py
VEHICLE_ATLAS_TOOL := tools/repack_vehicle_atlas.py

all: $(BIN)

status:
	$(PYTHON) tools/report_status.py

review: $(BIN)
	mkdir -p build/review-captures
	./$(BIN) --proving-slice-capture build/review-captures
	$(PYTHON) tools/build_game_review.py --captures build/review-captures \
		--output build/review --motion

$(BIN): $(OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
	$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

build/%.o: src/%.c src/game.h src/input.h src/localization.h src/production.h \
	src/font5x7.h \
	$(KILIX_TD_PUBLIC_HEADERS) \
	$(KILIX_ASSETS_ROOT)/include/kilix_assets.h \
	$(KILIX_UI_ROOT)/include/kilix_ui.h \
	$(KILIX_STORY_ROOT)/include/kilix_story.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world_top_down.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

build/render-layout-test: tests/render_layout.c $(BIN)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< \
		$(filter-out build/main.o build/render.o,$(OBJ)) \
		$(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

build/game.o: $(CAMPAIGN_HEADER) $(FIELD_MAP_HEADER)
build/field_guide.o build/story_state.o: $(CAMPAIGN_HEADER)
build/cinematics.o: $(CINEMATIC_HEADER)
build/render.o: $(NATIVE_CINEMATIC_HEADER)
build/localization.o: $(LOCALIZATION_HEADER)

$(CAMPAIGN_HEADER): $(CAMPAIGN_SOURCE) $(CAMPAIGN_COMPILER) \
		$(CINEMATIC_INDEX) $(RULES_MANIFEST) $(LOCALIZATION_LOCALE) \
		$(LOCALIZATION_COMPILER) | build
	$(PYTHON) $(CAMPAIGN_COMPILER) \
		--cinematic-index $(CINEMATIC_INDEX) \
		--rules $(RULES_MANIFEST) --locale $(LOCALIZATION_LOCALE) \
		$(CAMPAIGN_SOURCE) $@

$(FIELD_MAP_HEADER): $(FIELD_MAP_SOURCE) $(FIELD_MAP_COMPILER) \
		$(CAMPAIGN_SOURCE) | build
	$(PYTHON) $(FIELD_MAP_COMPILER) --campaign $(CAMPAIGN_SOURCE) \
		$(FIELD_MAP_SOURCE) $@

$(CINEMATIC_HEADER): $(CINEMATIC_INDEX) $(CINEMATIC_LOCALE) \
		$(CINEMATIC_DERIVATIVES) $(CINEMATIC_COMPILER) | build
	$(PYTHON) $(CINEMATIC_COMPILER) $(CINEMATIC_INDEX) \
		$(CINEMATIC_LOCALE) $(CINEMATIC_DERIVATIVES) $@

$(NATIVE_CINEMATIC_HEADER): $(NATIVE_CINEMATIC_SOURCE) \
		$(CINEMATIC_INDEX) $(CINEMATIC_DERIVATIVES) \
		$(NATIVE_CINEMATIC_COMPILER) | build
	$(PYTHON) $(NATIVE_CINEMATIC_COMPILER) \
		$(NATIVE_CINEMATIC_SOURCE) $(CINEMATIC_INDEX) $@ \
		--derivatives $(CINEMATIC_DERIVATIVES)

$(LOCALIZATION_HEADER): $(CAMPAIGN_SOURCE) $(RULES_MANIFEST) \
		$(LOCALIZATION_LOCALE) $(LOCALIZATION_COMPILER) | build
	$(PYTHON) $(LOCALIZATION_COMPILER) $(CAMPAIGN_SOURCE) \
		$(RULES_MANIFEST) $(LOCALIZATION_LOCALE) $@

build:
	mkdir -p $@

-include $(DEP)

test: $(BIN) test-headless test-content test-audio test-graphics \
	test-release-clean test-link

test-headless: $(BIN) build/render-layout-test | build
	./build/render-layout-test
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
	./$(BIN) --difficulty-test
	./$(BIN) --title-test
	mkdir -p build/title
	./$(BIN) --title-capture build/title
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
	mkdir -p -m 700 build/production-test
	./$(BIN) --production-test \
		"$(abspath build/production-test)"
	./$(BIN) --soak-test
	./$(BIN) --party-information-test
	./$(BIN) --loadout-safety-test
	./$(BIN) --input-test
	./$(BIN) --controls-check controls.cfg
	./$(BIN) --telemetry-test build/telemetry.json
	./$(BIN) --render-test build/skeleton.ppm
	mkdir -p build/presentation
	./$(BIN) --presentation-render-test build/presentation
	mkdir -p build/proving-slice
	./$(BIN) --proving-slice-capture build/proving-slice
	./$(BIN) --localization-render-test build/localization.ppm
	mkdir -p build/native-cinematics
	./$(BIN) --native-cinematic-render-test build/native-cinematics
	./$(BIN) --cinematic-render-test build/cinematic.ppm
	mkdir -p build/state-test
	./$(BIN) --save-test "$(abspath build/state-test)"
	./$(BIN) --fixture-test tests/fixtures
	./$(BIN) --audio-test
	./$(BIN) --audio-state-test
	./$(BIN) --graphics-test

test-content: test-profiles test-world-graph test-scale test-compiler-negative \
	test-render-goldens test-field-maps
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
		--game-source $(SRC)

test-world-graph:
	$(PYTHON) $(WORLD_GRAPH_VALIDATOR) $(CAMPAIGN_SOURCE)

test-scale:
	$(PYTHON) $(SCALE_VALIDATOR) $(SCALE_MANIFEST) \
		$(CAMPAIGN_SOURCE) $(RULES_MANIFEST)

# The ledger names an exact 1x PNG, an integer-scaled PNG and a palette report
# per row (spec 19). The builder materialises exactly those files from the
# captures the game wrote, and fails when the ledger and the captures disagree,
# so no row can name evidence that does not exist. It writes no checksum.
test-render-goldens: $(BIN)
	$(PYTHON) $(RENDER_GOLDEN_VALIDATOR) $(RENDER_GOLDEN_LEDGER) \
		$(RULES_MANIFEST)
	mkdir -p $(PROVING_SLICE_DIR)
	./$(BIN) --proving-slice-capture $(PROVING_SLICE_DIR)
	$(PYTHON) $(RENDER_GOLDEN_BUILDER) $(RENDER_GOLDEN_LEDGER) \
		$(PROVING_SLICE_DIR) --out $(RENDER_GOLDEN_DIR)

test-field-maps:
	$(PYTHON) $(FIELD_MAP_COMPILER) --campaign $(CAMPAIGN_SOURCE) \
		$(FIELD_MAP_SOURCE) --check-only

test-audio:
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-audio $(AUDIO_MANIFEST) $(AUDIO_LEDGER)

test-graphics:
	$(PYTHON) $(CHARACTER_ATLAS_TOOL)
	$(PYTHON) $(UI_ATLAS_TOOL)
	$(PYTHON) $(BACKDROP_TOOL)
	$(PYTHON) $(ENVIRONMENT_ATLAS_TOOL)
	$(PYTHON) $(ENEMY_ATLAS_TOOL)
	$(PYTHON) $(VEHICLE_ATLAS_TOOL)
	$(PYTHON) tools/repack_painted_effects.py
	$(PYTHON) $(NATIVE_GRAPHICS_VALIDATOR)
	$(PYTHON) $(NATIVE_CINEMATIC_COMPILER) \
		$(NATIVE_CINEMATIC_SOURCE) $(CINEMATIC_INDEX) \
		--derivatives $(CINEMATIC_DERIVATIVES) --check-only
	$(PYTHON) $(CINEMATIC_COMPILER) $(CINEMATIC_INDEX) \
		$(CINEMATIC_LOCALE) $(CINEMATIC_DERIVATIVES) --check-only
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-graphics $(GRAPHICS_MANIFEST)

# Raw chroma-key masters need the image-authoring toolchain. Keep this full
# derivation audit explicit; the portable suite validates the installed bank
# and pinned source inventory without requiring a local authoring setup.
test-painted-enemy-sources:
	$(PYTHON) tools/painted_enemy_pipeline.py --check-atlas

test-graphics-approval:
	$(PYTHON) $(NATIVE_GRAPHICS_VALIDATOR) --release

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

character-atlases:
	$(PYTHON) $(CHARACTER_ATLAS_TOOL) --write

ui-atlases:
	$(PYTHON) $(UI_ATLAS_TOOL) --write

battle-backdrops:
	$(PYTHON) $(BACKDROP_TOOL) --write

environment-atlas:
	$(PYTHON) $(ENVIRONMENT_ATLAS_TOOL) --write

enemy-atlas:
	$(PYTHON) $(ENEMY_ATLAS_TOOL) --write

vehicle-atlas:
	$(PYTHON) $(VEHICLE_ATLAS_TOOL) --write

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

authoring-gate: release-gate audio-check test-painted-enemy-sources

package: all test-graphics test-graphics-approval test-profiles test-scale test-render-goldens \
		test-release-clean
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
	test-scale test-compiler-negative test-render-goldens \
	test-audio test-graphics \
	character-atlases ui-atlases battle-backdrops environment-atlas \
	enemy-atlas vehicle-atlas \
	test-release-clean test-link audio music \
	audio-check test-shared test-clang sanitize release-gate package clean

.PHONY: authoring-gate cinematic-assets test-package test-graphics-approval
review-details: $(BIN)
	./$(BIN) --detail-presentation-capture build/detail-captures

.PHONY: review review-details review-campaign test-painted-enemy-sources status

review-campaign: $(BIN)
	./$(BIN) --campaign-presentation-capture build/campaign-presentation-captures
	$(PYTHON) tools/build_game_review.py --campaign \
		--captures build/campaign-presentation-captures --output build/campaign-review
