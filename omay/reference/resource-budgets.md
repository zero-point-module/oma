# Omay Resource Budgets

## Approval status

The project owner approved these ceilings unchanged with Task 0. They apply to the macOS SDL/UI-E gate and remain provisional hardware ceilings for ESP32/UI-F.

Do not relax a ceiling, substitute an unmeasured asset format, or add a broad animation without an explicit plan amendment and user approval.

## Static flash allocation

The combined generated-font and generated-image ceiling is 1,048,576 bytes.

| Allocation | Ceiling |
|---|---:|
| Generated images and static backgrounds | 524,288 bytes |
| Bundled Montserrat font data | 65,536 bytes |
| Unallocated contingency | 458,752 bytes |
| Combined ceiling | 1,048,576 bytes |

The four selected LVGL 9.5.0 bundled font objects were compiled with Apple Clang during Task 0. Their measured linked sections were:

| Font | Measured bytes |
|---|---:|
| Montserrat 10 | 9,445 |
| Montserrat 12 | 11,565 |
| Montserrat 16 | 15,985 |
| Montserrat 20 | 21,881 |
| Omay ellipsis, mood, and friends glyphs + two fallback descriptors | 364 |
| Total | 59,240 |

The total remains under the 65,536-byte font allocation.

## Provisional indexed-image estimate

This estimate is a planning bound, not generated-asset evidence. It assumes LVGL I8 data with one 1,024-byte, 256-entry palette per image.

| Planned material | Estimated bytes |
|---|---:|
| Nine 128×128 hero poses | 156,672 |
| Three profiles at 64×64, 32×32, and 16×16 | 25,344 |
| Six 128×128 dim/error hero variants | 104,448 |
| Two indexed 320×240 static backgrounds, if ultimately needed | 155,648 |
| Estimated generated images | 442,112 |
| Measured fonts plus estimated images | 501,288 |
| Headroom below 1 MiB | 547,288 |

The current plan is smaller than this estimate because the initial complete UI can reuse one pose per profile and draw backgrounds with LVGL. Alternate poses and pre-baked backgrounds are optional and evidence-driven.

A broad RGB565A8 sprite plan plus two RGB565 full-screen backgrounds would require 1,092,864 bytes before fonts, exceeding the combined ceiling by 44,288 bytes. That path is rejected as the default. If indexed output does not pass visual review, prune poses or backgrounds rather than silently increasing the ceiling.

## Executable runtime ceilings

| Metric | SDL/UI-E ceiling | ESP32/UI-F ceiling |
|---|---:|---:|
| Generated fonts plus image assets | 1,048,576 bytes | 1,048,576 flash bytes |
| Steady LVGL object count | 160 objects | 160 objects |
| Object-count growth after warm-up | 0 | 0 |
| UI-owned dynamic heap growth in 30-minute soak | ≤1,024 bytes | ≤1,024 bytes |
| Peak UI-owned heap, excluding platform draw buffers | record and report | ≤524,288 bytes total; ≤65,536 bytes internal RAM |
| UI task stack headroom | not applicable | at least 25% minimum free stack |
| Continuous-effect invalidation per frame | ≤7,680 pixels | ≤7,680 pixels |
| Full-screen invalidation | scene entry/exit only | scene entry/exit only |
| Ambient animation rate | ≤20 frames/s | ≤20 frames/s |
| Input-to-visible response | ≤100 ms | ≤100 ms |
| `lv_timer_handler` duration | p95 ≤16 ms on the current M2 host | p95 ≤20 ms and p99 ≤40 ms |
| Watchdog, assertion, or missed intent | 0 | 0 |

A 320×240 screen contains 76,800 pixels. The continuous invalidation ceiling is exactly ten percent of the display. One full RGB565 frame is 153,600 bytes; platform draw buffers are excluded from the UI-owned heap ceiling and remain a firmware-owner decision.

## Common configuration constraints

The first common configuration uses:

```text
LV_COLOR_DEPTH=16
LV_MEM_SIZE=64*1024
LV_USE_OS=LV_OS_NONE
software renderer
no runtime font engine
no runtime filesystem image loading
```

Generated art and font arrays are static. Shared UI code owns no separate allocator, protocol queue, network buffer, display buffer, or platform task.

## Required machine-readable reports

The simulator Makefile creates working reports through `assets-report`, `metrics`, `golden-check`, and `soak`. Ignored working output lives under `omay/build/reports/`; reviewed immutable summaries are copied to `omay/reference/evidence/` before a freeze commit:

```text
omay/build/reports/assets.json
omay/build/reports/ui-metrics.json
omay/build/reports/golden-check.json
omay/build/reports/soak.json
omay/reference/evidence/*.json
```

Required fields:

### `assets.json`

- source and generated hashes;
- format and dimensions;
- bytes per image and font;
- image, font, and combined totals;
- approved ceiling and pass/fail result.

### `ui-metrics.json`

- scene and fixture;
- steady and peak object count;
- heap baseline, peak, and end;
- handler sample count, p50, p95, p99, and maximum;
- invalidated pixels for every continuous effect;
- input-to-visible response samples;
- ceiling results.

### `golden-check.json`

- exact canonical scene count;
- manifest/hash-set validation;
- whether real simulator captures were checked;
- zero comparison errors;
- pass/fail result.

### `soak.json`

- duration;
- model-update count;
- intent count;
- object baseline/end/delta;
- heap baseline/peak/end/delta;
- assertions, missed intents, and failures;
- ceiling results.

Later hardware evidence belongs at:

```text
tests/device/evidence/ui-performance.json
```

It adds SPI flush area/time, task stack, PSRAM, internal heap, watchdog state, and BLE-activity evidence.

## Gate interpretation

- UI-E fails if any SDL ceiling is exceeded.
- A screenshot cannot establish interaction or performance compliance.
- Full-screen redraw during an ambient loop is a failure even when host frame time appears fast.
- Asset source size is not generated flash size; only compiled or linker-reported bytes count.
- UI-F remains blocked until the firmware owner confirms platform draw buffers and total-memory budgets and hardware evidence meets every device ceiling.
