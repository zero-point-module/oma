# Night Signal V2 integration brief

## Repository state

```text
Repository: /Users/nvcho/Desktop/oma
V1 commit: a7c1bcca6015ef4020a003daf115b653b498151e
V2 worktree: /Users/nvcho/Desktop/oma/.worktrees/omay-night-signal-v2
V2 branch: ui/omay-night-signal-v2
Pinned LVGL commit: 85aa60d18b3d5e5588d7b247abf90198f07c8a63
```

The user authorized the local V2 and firmware commits and immediate device integration. No push or PR is authorized.

## Final V2 status

- All ten production LVGL scenes implement the Night Signal direction.
- Public `oma_ui_*` API, `oma_ui_model_t`, scenes, keys, intents, and ESP32 source export remain unchanged.
- Offline action gating, unknown identity honesty, copied-interaction ownership, one-task LVGL ownership, and the portable boundary are preserved.
- Complete no-soak host gate passes: 26 Python tests, strict C tests, ten real goldens, assets, visual package, and all-scene metrics.
- Review findings for invalid-peer zero IDs, disconnected action legends, stale V1 evidence, and this stale brief were fixed and the full gate rerun.
- A new 30-minute V2 soak was explicitly deferred by the user and is not claimed as passed.

## Current measured ceilings

```text
Static fonts + images: 162,664 / 1,048,576 bytes
Static headroom: 885,912 bytes
Objects: 45 / 160
End object growth: 0
Transient object growth: 0
Heap end growth: 168 / 1,024 bytes
Continuous invalidation: 7,628 / 7,680 pixels
Continuous full-screen redraw: 0
Input response: 7,592 / 100,000 us
Host handler p95: 613 / 16,000 us
Failures: 0
```

## Authority and invariants

Night Signal V2 is a private visual-system and scene-composition replacement. It does not change protocol or domain behavior. Firmware remains authoritative for state, BLE, persistence, retries, hardware input, display setup, and intent execution.

Visual authority:

```text
omay/reference/visual-v2/DIRECTION.md
omay/reference/visual-v2/tokens.json
omay/reference/visual-v2/scene-matrix.md
omay/reference/visual-v2/screens/*.png
omay/reference/visual-v2/dimensions/*.png
omay/reference/visual-v2/contact-sheet-1x.png
omay/reference/visual-v2/contact-sheet-2x.png
omay/reference/visual-v2/MANIFEST.sha256
```

The reference PNGs are design targets. Production uses actual LVGL objects and generated character assets.

## Changed scope

Production/configuration:

```text
omay/config/lv_conf.h
omay/include/oma_ui_theme.h
omay/src/internal/oma_ui_internal.h
omay/src/oma_ui_components.c
omay/src/screens/oma_screen_{home,peer_select,outgoing,incoming,result,world_event,error}.c
```

Tests, goldens, metrics tooling, visual references, resource budgets, and the V2 plan change with the implementation. The exact committed file inventory is available with:

```bash
git diff --name-only a7c1bcca6015ef4020a003daf115b653b498151e..ui/omay-night-signal-v2
```

## Host evidence

```bash
make -C omay/simulator test assets-report metrics golden-check
```

Passed evidence:

```text
omay/reference/evidence/assets.json
omay/reference/evidence/ui-metrics.json
omay/reference/evidence/golden-check.json
omay/reference/evidence/MANIFEST.sha256
```

`soak.json` and `soak-historical-pre-hardening.json` are retained V1 evidence only. They do not approve V2.

## Firmware integration

The public headers and `omay/platform/esp32/oma_ui_component.cmake` are unchanged, so no adapter rewrite is required. Integration requires only:

1. combine the V2 branch with firmware commit `7b39231`;
2. update the firmware's immutable Omay content hash;
3. rebuild with pinned LVGL 9.5.0;
4. app-flash OMA-A;
5. verify boot, display, six controls, peer selection, greet, disconnect, and F3 BLE.

A compatibility build completed successfully before the final review fixes and confirmed the image fits the existing 1 MiB app partition with 14% free. The exact post-fix integration image must be rebuilt before flashing.

## Deferred evidence

- New 30-minute V2 host/device soak: deferred by user.
- OMA-B/two-device route: unavailable.
- Device-only display color, flush timing, stack, heap, physical controls, and BLE coexistence must be rechecked on OMA-A after flashing.
