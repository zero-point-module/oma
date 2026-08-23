# Handoff: Oma Device Screens (ESP32 + ILI9341)

## Overview
Seven canonical UI screens for the **oma** — an ESP32 companion device on the oma peer-to-peer network (repo: `zero-point-module/oma`). Each oma renders a pixel-art creature that displays messages relayed through its **omaway** gateway. The screens cover the full device state machine: idle, talking, talking-overflow, hearing (mic), transfer, incoming-request countdown, and error.

## About the Design Files
The files in this bundle are **design references created in HTML** — prototypes showing intended look, layout, and motion. They are NOT production code. The task is to **recreate these screens in the device firmware's rendering environment** (e.g. LVGL, TFT_eSPI, or a custom framebuffer renderer on the ESP32), using its established patterns. Open `Oma UI Explorations.dc.html` in a browser to see all seven screens live (side by side, animated).

## Fidelity
**High-fidelity.** The mock shows every screen at **2× scale (640×480 mock px = 320×240 device px)**. Halve every mock measurement for device pixels. All values below are already converted to **device px**.

## Display Hardware
- Controller: ILI9341, SPI, RGB565 (16-bit)
- 320×240 landscape, 4:3, 2.8"
- Crisp pixel-art rendering: nearest-neighbor only, no antialiasing dependence
- SPI budget: prefer partial redraws — every animation below is confined to a small dirty-rect; backgrounds are static once drawn

## Design Tokens (RGB888 → convert to RGB565)
Colors:
- `#0d0720` void background (default) · `#080414` deep night (idle) · `#120612` error background
- `#241744` faintest ink / hairlines · `#4b3a7a` muted · `#8f7ad6` mid violet · `#cdbfff` bright lavender · `#e6dcff` brightest text
- `#e8b74a` gold — reserved for REQUESTS, TX, and the gateway
- `#ff5c7a` rose — reserved for ERRORS
- `#7a5cff` / `#c44eff` violet accents · bubble fill `#e6dcff`, bubble ink `#1a1038` · chip bg `#1a1038`, chip border `#3c2a6e`

Typography (2 faces, pre-render as bitmap fonts):
- **Pixelify Sans** (pixel face) — all system text. Sizes: 8px (labels, chips, footers, buttons), 9px (status row), 11px (countdown number), 48px (idle clock). Letter-spacing ≈ 0.12em. Caps for system text.
- **Alegreya Italic** (serif face) — message/voice text only. Sizes: 12–13px (bubble text), 13px (dialog line), 15px (state line: "listening…", "message failed.").

Spacing: screen margin 13px; status row at y11; hairlines 1px; chip radius 3px; bubble radius 8px.

## Text Semantics (system-wide rules)
- **Identity** = chip: creature portrait 16×16 + NAME (bright) + short-id (muted). Peers without a portrait use their rune sigil (e.g. ᚱ PIP).
- **Requests are always gold** (`#e8b74a`), tagged `◔ REQUEST` style (1px gold border chip).
- **Errors are always rose** (`#ff5c7a`), tagged `✕ ERROR 0x7f` (1px rose border chip).
- **Messages** use the serif italic; **system text** uses pixel caps.

## Status Row (screens 2–7)
- Left, at (13, 11): portrait 16×16 (nearest-neighbor from 64×64 sprite) + creature name, 9px pixel caps.
- Right, at (…, 11): battery icon (13×7 outline, 1px stroke, 2×3 terminal nub, inner fill = charge %) + value; dot separator; clock icon (8px circle, 1px stroke, two 1px hands) + `HH:MM`.
- Séance screen tints the whole row muted (`#4b3a7a`); others use `#8f7ad6`.

## Screens (all 320×240)

### 1. THE NIGHT CLOCK — idle / low power (presence 0x00)
bg `#080414`. No status row. Crescent moon top-right: 27px disc `#cdbfff` @75% with a 25px bg-color disc overlapped (−7,−4). Time centered, 48px pixel `#8f7ad6`, y≈66. Creature 64×64 centered-x, bottom 24, at 40% opacity. Three "z" glyphs rising from its head: (cx+28, 11px, `#8f7ad6`), (cx+39, 9px, `#4b3a7a`), (cx+49, 7px, `#241744`) — float ±3px, 3s loop, 0.7s stagger. A shooting star (5×1px streak) crosses top-left every ~11s. Battery shown only when waking. Purpose: bedside clock; wake on message.

### 2. THE BUBBLE — talking (message fits)
Creature 128×128 at (28, bottom 20). Comic bubble top-right: x≈142→304, y38, fill `#e6dcff`, radius 8, hard drop shadow (+3, +3) rgba(122,92,255,.3), triangle tail 11px toward the mouth. Inside: sender identity chip (dark, portrait 16), then message 13px serif ink `#1a1038`. Gold spark ✴ flickers at the mouth (0.9s loop, ~8px region).

### 3. THE OVERFLOW — talking (message too long)
Same bubble grown: x17→303, y38. Text 12px serif, clipped at 77px height with a 16px fade-to-fill at the clip line. Pager row bottom-right inside bubble: `1/3` + blinking `▾` (8px pixel, `#7a5cff`). Two continuation dots (5px, 3px, fading) trail outside the bubble's lower-right. Creature 64×64 peeks from bottom-left corner (cropped −8px). Firmware: paginate by measured text height; page-flip on button press or auto-advance.

### 4. THE SÉANCE — hearing (microphone live)
bg `#080414`. Light beam: trapezoid from (43%→57% of width) at y0 widening to (22%→78%) at y240, vertical gradient lavender 40%→3% alpha. 1–2px motes fall inside the beam (2.4s, staggered). "listening…" 15px serif centered y48. Below (y≈75): `MIC ON` 8px + 5-bar level meter (bars 4px wide; heights 6/10/14/10/6; outer bars static faint, inner three pulse 0.7–0.9s staggered). Creature 128×128 centered, bottom-cropped −18px, looking up. Faint flanking stars twinkle outside the beam.

### 5. THE CONSTELLATION — transfer (live topology)
Star-chart. Two faint orbit rings (280 / 210 dia, 1px `#1a1038`/`#160d2e`) centered. Nodes:
- ME: creature 32×32 at (69,158) + `MERLE · ME` 8px below.
- OMAWAY hub: 8px gold diamond at (165,110) + pulsing 16px diamond ring + `OMAWAY` 8px gold label. All routes pass through it.
- Peers: 5px squares — TEX (bright + 16px portrait label, online), PIP (gold = busy), SAGE (bright, online), BO (hollow 1px outline = offline, dashed route).
Routes 1px from hub: me→hub (gradient muted→gold) and hub→TEX (gold→lavender) each carry a 4px packet dot traveling 2.4s (second delayed 1.2s — relay). Idle routes `#241744`. Top-right: ▲17 gold (TX) · ▼42 violet (RX) with 4px triangles. Footer y≈228: `RELAYING 0x9d11 → TEX · QUEUE 3/8` (8px; frame-id bright).

### 6. HIGH NOON — incoming request countdown (INTERACTION_REQUEST 0x10)
Two creatures face each other on a ground hairline (y177): local at x38, requester mirrored at right x38, both 64×64, names in 8px caps centered above each. Center column from y74: "pip wants to connect." 13px serif; buttons `ACCEPT` (gold fill, ink text, 9px, pad 3×9) and `DECLINE` (1px `#4b3a7a` border). Fuse across bottom (x20→300, y208): burned 60% = gradient muted→gold, remainder 1px dashed `#241744`; ✴ flame flickers at the burn point (0.8s); remaining seconds `9s` in 11px gold above the flame. Total window 15s (protocol INTERACTION_DECISION timeout). Map ACCEPT/DECLINE to the device's physical buttons.

### 7. THE RED COLUMN — error (0x7f)
Séance anatomy inverted: bg `#120612`, beam gradient rose 32%→2% alpha. Falling ✕ glyph (8px) high in the beam + two 2px motes. "message failed." 15px serif y48. Error chip `✕ ERROR 0x7f` (1px rose border, 8px text) centered y≈75. Buttons `RETRY` (rose fill) / `DISMISS` (border) at y≈106. Creature 128×128 centered, bottom-cropped, drawn desaturated/dimmed (pre-bake a grayscale sprite variant). Rose-dim flanking stars.

## Animations (all small dirty-rects)
- Star twinkle: two independent layers per screen, opacity 30↔90%, 3–5s, out of phase. Each star is 1–2px.
- Shooting star: 5×1 streak, translate ~(55,32)px over first 11% of an 11–15s loop, else invisible.
- Sparkle/flame ✴: opacity flicker 0.8–1s, ≤8px region.
- Packet dots: 4px, linear along a 1px route, 2.4s.
- Mic bars: 3 bars ≤4×14px, staggered pulse.
- z's: ±3px float, 3s, staggered.
- Falling motes: 1–2px, 2.4–2.6s linear, staggered (start invisible — equivalent of `animation-fill-mode: both`).

## State Machine ↔ Protocol (from repo `omaway/lib/protocol-constants.js`)
- NIGHT CLOCK: `PRESENCE.OFFLINE 0x00`, low power; wake on HELLO/message.
- BUBBLE / OVERFLOW: rendering a received message; send `ACK 0x7e` (APPLIED).
- SÉANCE: local mic capture state.
- CONSTELLATION: active TX/RX via omaway; `MAX_PEERS = 8`; queue cap 8.
- HIGH NOON: `INTERACTION_REQUEST 0x10` (GREET 0x01); decide within `TIMEOUTS_MS.INTERACTION_DECISION = 15000`; reply `INTERACTION_DECISION 0x11`.
- RED COLUMN: `ERROR 0x7f` (e.g. `INVALID_CRC 0x0005`); RETRY honors `RETRIES` limits.

## Assets
- `assets/tex.png` (cowboy frog) and `assets/merle.png` (wizard rodent) — 1254×1254 transparent PNGs, user-supplied. Downscale to **64×64** master sprites (nearest-neighbor); derive 32×32 and 16×16 minis by integer division. Only ever blit at 1× or 2×.
- All icons (battery, clock, arrows, diamond, moon, meter) are drawn primitives — specs above; no icon fonts.

## Files
- `Oma UI Explorations.dc.html` — the live mock: seven screens + THE LEXICON semantics card. Open in a browser (needs `support.js` and `assets/` beside it).
- `support.js` — mock runtime (browser preview only; irrelevant to firmware).
- `assets/tex.png`, `assets/merle.png` — creature sprites.
