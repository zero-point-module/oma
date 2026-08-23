# Omay

Omay is Oma's production LVGL user-interface module.

It is plain C11 built against LVGL 9.5.0. The same shared UI source and generated sprite arrays must run in a fixed 320×240 macOS SDL simulator and later integrate into the custom ESP-IDF firmware through platform adapters.

The directory is `omay/`. Public C symbols retain the `oma_ui_*` prefix.

## Current status

The production portable UI, all ten scenes, deterministic assets, real 320×240 SDL simulator, screenshot capture, machine metrics, host tests, independent reviews, and UI-A through UI-E gates are complete. The exact hardened binary passed a 2,279.292-second fail-fast SDL soak across all ten scenes after the static icon, disconnected-intent, and verification-tool hardening.

UI-F remains deliberately later. It requires firmware-owner source and verified ESP-IDF, display, input, buffer, rotation, byte-order, LVGL-task, locking, BLE-load, and device-memory evidence. No firmware details are inferred in this module.

## Pinned LVGL input

```text
LVGL_DIR=/Users/nvcho/Library/Caches/oma/lvgl-9.5.0
version=9.5.0
tag=v9.5.0
commit=85aa60d18b3d5e5588d7b247abf90198f07c8a63
tree=fd5efe2ee55abb93dbdfc7fa6952e81c647d4f70
```

The checkout was clean when Task 0 was recorded. Do not download or substitute another LVGL copy.

## Portable boundary

Shared code under future `include/` and `src/` may include only LVGL public headers, C standard-library headers, and Omay-owned portable headers.

Shared UI code must not include or call:

- SDL;
- ESP-IDF or FreeRTOS;
- BLE, NVS, protocol codecs, queues, or retries;
- GPIO, I2C, SPI, ILI9341, TCA9534, or board APIs;
- `lv_init`, display creation, tick ownership, platform locking, or platform teardown.

The UI receives an immutable bounded `oma_ui_model_t` presentation snapshot and emits `oma_ui_intent_t` intents. It never parses frames, sends protocol messages, decides ACK behavior, mutates Oma state, or retains borrowed mutable pointers.

## Frozen product limits

- Resolution: 320×240 landscape.
- Input: UP, DOWN, LEFT, RIGHT, SELECT, CANCEL.
- Peer list: at most eight 16-byte Oma IDs plus presence.
- Interaction: `GREET` only.
- Decision presentation deadline: at most 15 supplied seconds.
- World event: `MOOD_BOOST` only.
- Protocol errors: exact 16-bit code `0x0001..0x0010`.
- Remote names, portraits, and profiles exist only through a local presentation map.

The version 1 wire contract remains unchanged.

## Source art

Current source art remains under the repository-root `sprites/` directory. It is not duplicated under Omay.

```text
sprites/
├── oma_bunny/{idle1,idle2,talk}.png
├── oma_carpincho/{idle1,idle2,talk}.png
├── oma_dwarf/{idle1,idle2,talk}.png
└── oma_sapo/{idle1,idle2,talk}.png
```

The repository-root sprite families are the sole character-art source. Production currently uses one reviewed `idle1` hero from each family; the dwarf matte is removed deterministically. Alternate `idle2` and `talk` poses remain deferred because they are not needed for the complete scene flow and several contain baked backgrounds.

`tools/prepare_sprites.py` uses the existing Pillow 11.3.0 installation to produce 16 deterministic LVGL I8 arrays: four profiles at 128, 64, 32, and 16 pixels. `assets/manifest.json` records source/output hashes, byte counts, symbols, format, and deferral rationale. No new character art is generated.

No runtime image scaling, grayscale, blur, broad alpha transform, or network asset load is allowed.

## Font decision

Use LVGL's bundled Montserrat Medium bitmap fonts at 10, 12, 14, and 16 pixels. The 14-pixel font is the default. A 300-byte Omay fallback font supplies the compact-ID ellipsis plus heart/mood and two-person/friends glyphs; energy uses Montserrat's existing `LV_SYMBOL_CHARGE` lightning glyph. Other decorative marks are LVGL primitives.

This path requires no font download, no `lv_font_conv`, no FreeType, and no runtime TTF. Pixelify Sans and Alegreya are optional later visual refinements, not prerequisites.

## Build posture

The available simulator toolchain is sufficient without installation:

```text
Apple Clang 21.0.0
GNU Make 3.81
SDL2 2.32.0
Python 3.9.6
Pillow 11.3.0
```

SDL flags come from:

```bash
/opt/homebrew/bin/sdl2-config --cflags --libs
```

CMake, Ninja, and `pkg-config` are not required. The simulator Makefile compiles LVGL and Omay once into reusable static libraries, keeping focused test links fast.

```bash
# Build the simulator and fast host gates
make -C omay/simulator all

# Complete host suite: Python, strict C, boundary, assets, visuals, screens
make -C omay/simulator test

# Headless smoke
make -C omay/simulator smoke

# Run or capture one canonical scene
omay/simulator/build/omay-sim --scene incoming-greet --frames 120
SDL_VIDEODRIVER=dummy omay/simulator/build/omay-sim \
  --scene incoming-greet --frames 30 --screenshot /tmp/incoming.png

# Exercise countdown/focus/press updates and emit JSON metrics
SDL_VIDEODRIVER=dummy omay/simulator/build/omay-sim \
  --scene incoming-greet --exercise --frames 120 \
  --metrics omay/build/reports/incoming.json

# Generate all-scene metrics and frozen working reports
make -C omay/simulator metrics
make -C omay/simulator assets-report
make -C omay/simulator golden-check

# Required 30-minute, fail-fast ten-scene SDL soak
make -C omay/simulator soak SOAK_SECONDS=1800
```

Canonical scene names are `home-disconnected`, `home-connected`, `peer-select`, `outgoing-pending`, `incoming-greet`, `result-accepted`, `result-rejected`, `result-other`, `world-mood-boost`, and `protocol-error`. `--hold-key select|cancel|up|down|left|right` keeps a physical control depressed through capture.

## Development order

Use strict vertical TDD:

1. Add one failing behavior test.
2. Run it and confirm the expected failure.
3. Add the minimum production code.
4. Run the focused test.
5. Run the related suite.
6. Refactor only while green.

First establish the public contract, portable-boundary gate, and one SDL LVGL root sequentially. After that foundation is stable, independent work can use `.worktrees/` for core components, assets, simulator evidence, and separate screen families. Shared registries and integration files remain single-owner surfaces.

## Verification evidence

- `tests/golden/*.png` and `tests/golden/MANIFEST.sha256` — reviewed raw 320×240 implementation goldens.
- `tools/compare_screenshot.py` — exact/tolerant masked screenshot comparator.
- `reference/evidence/assets.json` — frozen deterministic image and measured-font allocation report.
- `reference/evidence/ui-metrics.json` — frozen ten-scene object, heap, handler, input, and invalidation evidence.
- `reference/evidence/golden-check.json` — frozen exact hash and ten-scene real-capture result.
- `reference/evidence/soak-historical-pre-hardening.json` — historical successful soak; not final-binary acceptance.
- `reference/evidence/soak.json` — exact final-binary soak evidence, added only after completion.
- `build/reports/*.json` — ignored, regenerable working reports from the Make targets.

The current hardened build passes every short-run SDL ceiling: 71 maximum objects, zero end or transient object growth, 168-byte heap end delta, 0.867 ms maximum scene p95 handler time, 7,384 maximum continuously invalidated pixels, zero continuous full-screen invalidations, 1.234 ms maximum input-to-visible response, and zero reported failures. Static resources total 154,444 bytes with 894,132 bytes of headroom.

The historical pre-hardening soak ran for 2,258.365 seconds and remains preserved for provenance. The authoritative exact-final-binary soak then ran for 2,279.292 seconds across all ten scenes, processed 8,995 model updates and 900 intents, missed zero intents, ended with zero object delta, grew zero objects transiently, retained a 71-object maximum and 168-byte heap end delta, and passed every duration, object, heap, assertion, invalidation, full-screen, handler, and input-response gate.

## Authoritative records

- `reference/original.sha256` — immutable current sprite-source hashes.
- `reference/resource-budgets.md` — user-approved numeric ceilings.
- `../docs/wire-contract.md` — frozen version 1 protocol authority.
- `../.hermes/plans/2026-08-23_013603-oma-lvgl-ui.md` — implementation sequence, as amended by the recorded Omay directory, font, sprite, and asset-scope decisions.
