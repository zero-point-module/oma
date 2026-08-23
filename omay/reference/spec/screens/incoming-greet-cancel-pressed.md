# incoming-greet-cancel-pressed

Implementation-independent target for `incoming-greet`; edge fixture: **countdown-zero cancel-pressed**.

## Bounds
Canvas [0,0,320,240]; safe margin 13 px; title [13,10,294,19]; content [13,38,294,158]; physical hint rail [0,207,320,33]. All coordinates are x,y,w,h device pixels.

## Typography
Intended LVGL fonts: Montserrat Medium 16 for scene title (line 19, max 28 glyphs); Montserrat 14 for primary values (line 17, max 26); Montserrat 12 for metadata (line 15, max 34); Montserrat 10 for critical hints (line 13, max 30). Pillow default is only a bounded visual stand-in. Left aligned unless the render centers a value.

## Focus and pressed states
SELECT [8,212,143,22] and CANCEL [169,212,143,22]; focused uses a 2 px outline and gold fill; pressed moves down 2 px, inverts text, and loses shadow. Focus persists until scene exit or directional change. Disabled actions have no focus and use muted text.

## Truncation
IDs use `A1B2…C3D4`; the ellipsis is a three-dot LVGL primitive because the bundled font omits U+2026. Visible collisions expand both labels to first four and last four bytes. One-line labels clip inside their bounds; fixed copy never wraps. A valid unknown profile keeps its bounded ID beside an unknown silhouette. An absent interaction participant shows UNKNOWN and no stale ID. Maximum peer rows: 8.

## Countdown
[66,153,188,12], supplied 0..15 seconds, numeric label centered at y=135.

## Animation and dirty rectangle
Optional sparkle [151,102,18,18] (324 px), 4 frames at 8 fps; ambient mote [270,80,12,12] (144 px), 6 frames at 10 fps. Never exceed 7,680 px per frame. On interruption, stop immediately and render the final static frame. Static fallback is the supplied PNG.

## Edge coverage
This fixture covers countdown-zero cancel-pressed. Package companions collectively cover zero/min/max values, local/known/unknown profiles, eight peers, missing profile, collision-expanded IDs, countdown 15/0, focus/pressed states, results, error codes 0x0001/0x0010/unknown, and sequence gap. Values outside bounds clamp before presentation.

## Visual diff
Mask: glyph interiors and sprite pixels, because Pillow's stand-in font and source-art rasterization are not LVGL output. Component bounds, focus outlines, rail geometry, and flat palette regions outside those masks are exact. Outside masks, per-channel absolute difference <= 8 with at most 0.5% differing pixels. This target is separate from implementation goldens and does not approve them.
