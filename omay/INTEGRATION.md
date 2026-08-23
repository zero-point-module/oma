# Omay firmware integration

Omay is a portable, presentation-only LVGL 9.5.0 component. Firmware integration must supply platform lifecycle, display, input, locking, authoritative models, and intent handling without modifying shared UI behavior.

## Pinned dependency

```text
LVGL version: 9.5.0
Tag: v9.5.0
Commit: 85aa60d18b3d5e5588d7b247abf90198f07c8a63
Host-audited tree: fd5efe2ee55abb93dbdfc7fa6952e81c647d4f70
```

The host uses `/Users/nvcho/Library/Caches/oma/lvgl-9.5.0`. Firmware must provide the same LVGL release and the common feature contract in `config/lv_conf.h`; a different checkout or incompatible configuration is an integration stop condition.

## Component inputs

`platform/esp32/oma_ui_component.cmake` exports neutral source and include lists. It intentionally does not call `idf_component_register()` or assume a firmware component name.

Shared inputs are:

- `include/oma_ui.h`
- `include/oma_ui_types.h`
- `include/oma_ui_theme.h`
- `src/*.c`
- `src/screens/*.c`
- `assets/generated/*.c`
- `assets/generated/oma_assets.h`
- `config/lv_conf.h`

None of these inputs depends on SDL, FreeRTOS, BLE, NVS, GPIO, I²C, SPI, or a host runtime. The portable-boundary test enforces that property.

## Public lifecycle

```c
bool oma_ui_init(oma_ui_intent_callback_t callback, void *context);
void oma_ui_render(const oma_ui_model_t *model);
void oma_ui_handle_key(oma_ui_key_t key, bool pressed);
void oma_ui_deinit(void);
```

Rules:

1. Initialize LVGL, display, tick, lock, and the owner task before `oma_ui_init()`.
2. Call all Omay and LVGL functions from the one firmware-defined LVGL owner context under its consistent lock.
3. Pass immutable, fully copied `oma_ui_model_t` snapshots to `oma_ui_render()`.
4. Treat emitted intents as requests to the controller/domain layer. The callback must not make the UI authoritative.
5. Deliver both press and release edges. Omay deduplicates held/bounced press events at its boundary.
6. Call `oma_ui_deinit()` before destroying the display or LVGL runtime.

## Logical keys

Firmware maps the physical controls to:

```text
OMA_UI_KEY_UP
OMA_UI_KEY_DOWN
OMA_UI_KEY_LEFT
OMA_UI_KEY_RIGHT
OMA_UI_KEY_SELECT
OMA_UI_KEY_CANCEL
```

The board adapter owns active-low handling, expander reads, debounce, and timestamps. Shared UI owns only logical edge behavior and visible pressed feedback.

## Display and flush contract

The firmware owner must provide:

- a 320×240 landscape LVGL display;
- RGB565-compatible color handling and verified byte order;
- partial draw buffers within firmware-owned memory budgets;
- asynchronous flush completion with exactly one matching `lv_display_flush_ready()`;
- one LVGL tick source;
- one owner task and one consistent lock;
- no runtime image scaling, filesystem asset loading, or network asset access.

Omay does not call `lv_init()`, create a display, select rotation, own a tick, allocate platform draw buffers, or signal flush completion.

## Model and intent ownership

The adapter/controller converts authoritative state into bounded UI fields. Omay never parses protocol frames, sends BLE messages, retries operations, mutates Oma state, or assumes firmware queues. Interaction participants are copied into `interaction_peer`; peer-list reordering must not replace an active interaction participant.

## Assets and provenance

`assets/manifest.json` records every generated I8 source/output hash, symbol, dimensions, format, and byte count. `assets/licenses/PROVENANCE.md` records the current user-supplied provenance status. Public redistribution remains gated until a rights basis is documented there.

Typography uses bundled Montserrat 10/12/14/16. The shared `oma_ui_components.c` adds a 300-byte static fallback block for the ID ellipsis, heart/mood, and two-person/friends glyphs; energy uses Montserrat's existing lightning symbol. No runtime font engine is required.

Reviewed simulator goldens and hashes are in `tests/golden/`. They are host baselines, not proof of device color, SPI, rotation, or timing.

## Device gate UI-F

Hardware acceptance remains pending until the firmware owner can provide evidence for:

- the same shared sources and generated assets compiling under the project ESP-IDF environment;
- one-task LVGL ownership and lock behavior;
- verified ILI9341 orientation, RGB565 byte order, partial flush geometry, and flush-ready timing;
- all six physical controls;
- no missed intent under BLE activity;
- input-to-visible response at or below 100 ms;
- object-count growth of zero;
- UI-owned heap growth at or below 1,024 bytes;
- peak/internal memory and at least 25% task-stack headroom;
- no watchdog or assertion during a 30-minute hardware soak.

Do not claim UI-F from SDL evidence. Firmware-specific wrapper details must be completed against the actual firmware source when it becomes available.
