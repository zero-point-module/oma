CC := /usr/bin/clang
AR := /usr/bin/ar
PYTHON := /usr/bin/python3
SDL2_CONFIG := /opt/homebrew/bin/sdl2-config
LVGL_DIR ?= /Users/nvcho/Library/Caches/oma/lvgl-9.5.0

OMAY_DIR := $(abspath ..)
BUILD_DIR := $(CURDIR)/build
SIM_BIN := $(BUILD_DIR)/omay-sim
LVGL_LIB := $(BUILD_DIR)/liblvgl.a
OMAY_LIB := $(BUILD_DIR)/libomay.a
REPORT_DIR := $(OMAY_DIR)/build/reports
METRIC_FRAMES ?= 120
SOAK_SECONDS ?= 1800
SOAK_REPORT ?= $(REPORT_DIR)/soak.json

INTENT_TEST_BIN := $(BUILD_DIR)/test_ui_intents
COMPONENT_TEST_BIN := $(BUILD_DIR)/test_ui_components
THEME_TEST_BIN := $(BUILD_DIR)/test_ui_theme
STATE_TEST_BIN := $(BUILD_DIR)/test_ui_states
ROUTER_TEST_BIN := $(BUILD_DIR)/test_ui_router
LIFECYCLE_TEST_BIN := $(BUILD_DIR)/test_ui_lifecycle
SIM_MODEL_TEST_BIN := $(BUILD_DIR)/test_sim_model
HOME_PEER_TEST_BIN := $(BUILD_DIR)/test_screen_home_peer
INTERACTION_SCREEN_TEST_BIN := $(BUILD_DIR)/test_screen_interaction
RESULTS_EVENTS_TEST_BIN := $(BUILD_DIR)/test_screen_results_events

STRICT_CFLAGS := -std=c11 -Wall -Wextra -Werror -pedantic -MMD -MP
LVGL_CFLAGS := -std=c11 -MMD -MP
SDL_CFLAGS := $(shell $(SDL2_CONFIG) --cflags)
SDL_LIBS := $(shell $(SDL2_CONFIG) --libs)
COMMON_CPPFLAGS := -I$(LVGL_DIR) -I$(OMAY_DIR)/include \
	-I$(OMAY_DIR)/assets/generated -I$(CURDIR) \
	-DLV_CONF_PATH=\"$(OMAY_DIR)/config/lv_conf.h\" \
	-DOMA_UI_PLATFORM_SDL=1

LVGL_REL_SRCS := $(shell git -C $(LVGL_DIR) ls-files 'src/*.c' 'src/**/*.c')
LVGL_OBJS := $(addprefix $(BUILD_DIR)/lvgl/,$(LVGL_REL_SRCS:.c=.o))
SIM_REL_SRCS := main.c oma_sim_capture.c oma_sim_display.c oma_sim_input.c \
	oma_sim_metrics.c oma_sim_model.c
SIM_OBJS := $(addprefix $(BUILD_DIR)/sim/,$(SIM_REL_SRCS:.c=.o))
OMAY_REL_SRCS := src/oma_ui.c src/oma_ui_components.c src/oma_ui_theme.c
OMAY_CORE_OBJS := $(addprefix $(BUILD_DIR)/omay/,$(OMAY_REL_SRCS:.c=.o))
SCREEN_SRCS := $(wildcard $(OMAY_DIR)/src/screens/*.c)
SCREEN_OBJS := $(patsubst $(OMAY_DIR)/%.c,$(BUILD_DIR)/omay/%.o,$(SCREEN_SRCS))
ASSET_SRCS := $(wildcard $(OMAY_DIR)/assets/generated/*.c)
ASSET_OBJS := $(patsubst $(OMAY_DIR)/%.c,$(BUILD_DIR)/omay/%.o,$(ASSET_SRCS))
OMAY_OBJS := $(OMAY_CORE_OBJS) $(SCREEN_OBJS) $(ASSET_OBJS)

.PHONY: all quick checks boundary-check boundary-test contract-test intent-test \
	component-test theme-test state-test router-test lifecycle-test sim-model-test screen-tests \
	home-peer-test interaction-screen-test results-events-test assets-check \
	assets-report visual-spec-check visual-v2-check golden-check metrics soak reports \
	python-tests test smoke clean

all: quick $(SIM_BIN)

quick: boundary-check contract-test intent-test component-test theme-test \
	state-test router-test lifecycle-test sim-model-test assets-check visual-spec-check \
	visual-v2-check

checks: quick screen-tests golden-check

boundary-check:
	$(PYTHON) $(OMAY_DIR)/tests/check_portable_boundary.py --root $(OMAY_DIR)

boundary-test:
	$(PYTHON) $(OMAY_DIR)/tests/test_portable_boundary.py

assets-check:
	$(PYTHON) $(OMAY_DIR)/tools/verify_assets.py \
		--repo-root $(OMAY_DIR)/.. --assets $(OMAY_DIR)/assets

assets-report:
	$(PYTHON) $(OMAY_DIR)/tools/verify_assets.py \
		--repo-root $(OMAY_DIR)/.. --assets $(OMAY_DIR)/assets \
		--report $(REPORT_DIR)/assets.json

golden-check: $(SIM_BIN)
	$(PYTHON) $(OMAY_DIR)/tools/verify_goldens.py \
		--golden-dir $(OMAY_DIR)/tests/golden --binary $(SIM_BIN) \
		--report $(REPORT_DIR)/golden-check.json

metrics: $(SIM_BIN)
	$(PYTHON) $(OMAY_DIR)/tools/run_metrics.py \
		--binary $(SIM_BIN) --frames $(METRIC_FRAMES) \
		--report $(REPORT_DIR)/ui-metrics.json

soak: $(SIM_BIN)
	$(PYTHON) $(OMAY_DIR)/tools/run_soak.py \
		--duration-seconds $(SOAK_SECONDS) --report $(SOAK_REPORT)

reports: assets-report metrics golden-check

visual-spec-check:
	$(PYTHON) $(OMAY_DIR)/tools/verify_visual_spec.py

visual-v2-check:
	$(PYTHON) $(OMAY_DIR)/tools/render_visual_v2.py --verify

python-tests:
	$(PYTHON) -m pytest -q $(OMAY_DIR)/tests/test_*.py

contract-test: $(BUILD_DIR)/test_ui_contract
	$(BUILD_DIR)/test_ui_contract

$(BUILD_DIR)/test_ui_contract: $(OMAY_DIR)/tests/test_ui_contract.c \
		$(OMAY_DIR)/include/oma_ui.h $(OMAY_DIR)/include/oma_ui_types.h
	@mkdir -p $(dir $@)
	$(CC) $(STRICT_CFLAGS) -I$(OMAY_DIR)/include $< -o $@

intent-test: $(INTENT_TEST_BIN)
	$(INTENT_TEST_BIN)

component-test: $(COMPONENT_TEST_BIN)
	$(COMPONENT_TEST_BIN)

theme-test: $(THEME_TEST_BIN)
	$(THEME_TEST_BIN)

state-test: $(STATE_TEST_BIN)
	$(STATE_TEST_BIN)

$(BUILD_DIR)/test_ui_%.o: $(OMAY_DIR)/tests/test_ui_%.c \
		$(OMAY_DIR)/src/internal/oma_ui_internal.h $(OMAY_DIR)/config/lv_conf.h
	@mkdir -p $(dir $@)
	$(CC) $(STRICT_CFLAGS) $(COMMON_CPPFLAGS) $(SDL_CFLAGS) \
		-I$(OMAY_DIR)/src -c $< -o $@

$(INTENT_TEST_BIN): $(BUILD_DIR)/test_ui_intents.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

$(COMPONENT_TEST_BIN): $(BUILD_DIR)/test_ui_components.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

$(THEME_TEST_BIN): $(BUILD_DIR)/test_ui_theme.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

$(STATE_TEST_BIN): $(BUILD_DIR)/test_ui_states.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

router-test: $(ROUTER_TEST_BIN)
	$(ROUTER_TEST_BIN)

$(ROUTER_TEST_BIN): $(BUILD_DIR)/test_ui_router.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

lifecycle-test: $(LIFECYCLE_TEST_BIN)
	$(LIFECYCLE_TEST_BIN)

$(LIFECYCLE_TEST_BIN): $(BUILD_DIR)/test_ui_lifecycle.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

sim-model-test: $(SIM_MODEL_TEST_BIN)
	$(SIM_MODEL_TEST_BIN)

$(BUILD_DIR)/test_sim_model.o: $(OMAY_DIR)/tests/test_sim_model.c \
		$(CURDIR)/oma_sim.h $(OMAY_DIR)/include/oma_ui_types.h
	@mkdir -p $(dir $@)
	$(CC) $(STRICT_CFLAGS) $(COMMON_CPPFLAGS) $(SDL_CFLAGS) -c $< -o $@

$(SIM_MODEL_TEST_BIN): $(BUILD_DIR)/sim/oma_sim_model.o $(BUILD_DIR)/test_sim_model.o
	$(CC) $^ -o $@

screen-tests: home-peer-test interaction-screen-test results-events-test

home-peer-test: $(HOME_PEER_TEST_BIN)
	$(HOME_PEER_TEST_BIN)

interaction-screen-test: $(INTERACTION_SCREEN_TEST_BIN)
	$(INTERACTION_SCREEN_TEST_BIN)

results-events-test: $(RESULTS_EVENTS_TEST_BIN)
	$(RESULTS_EVENTS_TEST_BIN)

$(BUILD_DIR)/test_screen_%.o: $(OMAY_DIR)/tests/test_screen_%.c \
		$(OMAY_DIR)/src/internal/oma_ui_internal.h $(OMAY_DIR)/config/lv_conf.h
	@mkdir -p $(dir $@)
	$(CC) $(STRICT_CFLAGS) $(COMMON_CPPFLAGS) $(SDL_CFLAGS) \
		-I$(OMAY_DIR)/src -c $< -o $@

$(HOME_PEER_TEST_BIN): $(BUILD_DIR)/test_screen_home_peer.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

$(INTERACTION_SCREEN_TEST_BIN): $(BUILD_DIR)/test_screen_interaction.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

$(RESULTS_EVENTS_TEST_BIN): $(BUILD_DIR)/test_screen_results_events.o $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $< $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lm -o $@

$(BUILD_DIR)/lvgl/%.o: $(LVGL_DIR)/%.c $(OMAY_DIR)/config/lv_conf.h
	@mkdir -p $(dir $@)
	$(CC) $(LVGL_CFLAGS) $(COMMON_CPPFLAGS) $(SDL_CFLAGS) -c $< -o $@

$(BUILD_DIR)/sim/%.o: $(CURDIR)/%.c $(CURDIR)/oma_sim.h \
		$(OMAY_DIR)/include/oma_ui.h $(OMAY_DIR)/config/lv_conf.h
	@mkdir -p $(dir $@)
	$(CC) $(STRICT_CFLAGS) $(COMMON_CPPFLAGS) $(SDL_CFLAGS) -c $< -o $@

$(BUILD_DIR)/omay/%.o: $(OMAY_DIR)/%.c $(OMAY_DIR)/config/lv_conf.h \
		$(OMAY_DIR)/include/oma_ui.h $(OMAY_DIR)/include/oma_ui_types.h
	@mkdir -p $(dir $@)
	$(CC) $(STRICT_CFLAGS) $(COMMON_CPPFLAGS) -I$(OMAY_DIR)/src -c $< -o $@

$(LVGL_LIB): $(LVGL_OBJS)
	@rm -f $@
	@$(AR) rcs $@ $^

$(OMAY_LIB): $(OMAY_OBJS)
	@rm -f $@
	@$(AR) rcs $@ $^

$(SIM_BIN): $(SIM_OBJS) $(OMAY_LIB) $(LVGL_LIB)
	$(CC) $(SIM_OBJS) $(OMAY_LIB) $(LVGL_LIB) $(SDL_LIBS) -lz -lm -o $@

test: boundary-test python-tests checks

smoke: $(SIM_BIN)
	SDL_VIDEODRIVER=dummy $(SIM_BIN) --frames 3

clean:
	rm -rf $(BUILD_DIR)

-include $(LVGL_OBJS:.o=.d) $(OMAY_OBJS:.o=.d) $(SIM_OBJS:.o=.d)
