#!/usr/bin/env python3
"""Generate once and verify independent 320x240 Omay visual targets."""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
SPEC = ROOT / "reference" / "spec"
SCREENS = SPEC / "screens"
SPRITES = ROOT.parent / "sprites"
W, H = 320, 240
P = {
    "void": "#0d0720", "violet": "#241744", "panel": "#1a1038",
    "gold": "#e8b74a", "cream": "#e6dcff", "lavender": "#cdbfff",
    "muted": "#8f7ad6", "rose": "#ff5c7a", "green": "#7ee0a3",
    "ink": "#0d0720", "line": "#3c2a6e",
}
VARIANTS = [
    ("home-disconnected", "home-disconnected", "HOME / DISCONNECTED", "zero-min-max", "none"),
    ("home-disconnected", "home-disconnected-missing-profile", "HOME / UNKNOWN PROFILE", "missing-profile", "none"),
    ("home-connected", "home-connected", "HOME / OMAWAY LINKED", "available-peer", "select"),
    ("home-connected", "home-connected-zero-peers", "HOME / NO PEERS", "zero-peers", "none"),
    ("peer-select", "peer-select", "SELECT PEER", "one-peer", "select-cancel"),
    ("peer-select", "peer-select-max-collision", "SELECT PEER 8 / 8", "max-eight collision-expanded", "select-cancel"),
    ("outgoing-pending", "outgoing-pending", "GREET SENT", "countdown-15", "none"),
    ("outgoing-pending", "outgoing-pending-zero", "GREET SENT", "countdown-zero missing-profile", "none"),
    ("incoming-greet", "incoming-greet-select-focus", "GREET FROM A1B2…C3D4", "countdown-15 select-focus", "select-cancel"),
    ("incoming-greet", "incoming-greet-cancel-pressed", "GREET FROM UNKNOWN", "countdown-zero cancel-pressed", "select-cancel"),
    ("result-accepted", "result-accepted", "GREET ACCEPTED", "known-profile", "dismiss"),
    ("result-accepted", "result-accepted-collision-id", "GREET ACCEPTED", "collision-expanded ID", "dismiss"),
    ("result-rejected", "result-rejected", "GREET REJECTED", "no-state-change", "dismiss"),
    ("result-rejected", "result-rejected-missing-profile", "GREET REJECTED", "missing-profile", "dismiss"),
    ("result-other", "result-other-timeout", "TIMEOUT", "minimum timeout", "dismiss"),
    ("result-other", "result-other-failed", "FAILED", "unavailable/failed coverage", "dismiss"),
    ("world-mood-boost", "world-mood-boost", "WORLD MOOD BOOST", "mood-max-clamp", "dismiss"),
    ("world-mood-boost", "world-mood-boost-interrupted", "WORLD MOOD BOOST", "interruption static-fallback", "dismiss"),
    ("protocol-error", "protocol-error-min", "PROTOCOL ERROR 0x0001", "minimum-code", "dismiss"),
    ("protocol-error", "protocol-error-max-gap", "SEQUENCE GAP 0x0010", "maximum-code sequence-gap", "dismiss"),
    ("protocol-error", "protocol-error-unknown", "UNKNOWN ERROR 0xFFFF", "unknown-code", "dismiss"),
]


def font():
    return ImageFont.load_default()


def text(draw, xy, value, fill="cream", anchor=None):
    draw.text(xy, value, font=font(), fill=P[fill], anchor=anchor)


def draw_heart(draw, x, y, fill="cream"):
    draw.polygon(((x, y + 2), (x + 2, y), (x + 4, y + 1),
                  (x + 6, y), (x + 8, y + 2), (x + 8, y + 4),
                  (x + 4, y + 8), (x, y + 4)), fill=P[fill])


def draw_bolt(draw, x, y, fill="cream"):
    draw.polygon(((x + 4, y), (x + 1, y + 5), (x + 4, y + 5),
                  (x + 2, y + 10), (x + 8, y + 3), (x + 5, y + 3)),
                 fill=P[fill])


def draw_friends(draw, x, y, fill="cream"):
    draw.ellipse((x + 1, y, x + 4, y + 3), fill=P[fill])
    draw.ellipse((x + 8, y, x + 11, y + 3), fill=P[fill])
    draw.rectangle((x, y + 5, x + 5, y + 9), fill=P[fill])
    draw.rectangle((x + 7, y + 5, x + 12, y + 9), fill=P[fill])


def sprite(name, size):
    source = SPRITES / ("oma_sapo" if name == "tex" else "oma_carpincho") / "idle1.png"
    im = Image.open(source).convert("RGBA")
    alpha = im.getchannel("A")
    box = alpha.getbbox()
    im = im.crop(box)
    im.thumbnail((size, size), Image.Resampling.LANCZOS)
    return im


def unknown_profile(draw, box):
    x1, y1, x2, y2 = box
    draw.rounded_rectangle(box, 12, outline=P["muted"], width=2)
    draw.ellipse((x1 + 18, y1 + 14, x2 - 18, y2 - 26), outline=P["muted"], width=2)
    text(draw, ((x1 + x2) // 2, y2 - 14), "UNKNOWN", "muted", "ma")


def draw_reference(scene, slug, title, edge):
    im = Image.new("RGBA", (W, H), P["void"])
    d = ImageDraw.Draw(im)
    # Pre-baked two-stop night field; reference only, not an implementation render.
    for y in range(H):
        t = y / (H - 1)
        a, b = (8, 4, 20), (13, 7, 32)
        c = tuple(round(a[i] * (1 - t) + b[i] * t) for i in range(3)) + (255,)
        d.line((0, y, W, y), fill=c)
    for x, y in ((18,25),(51,52),(287,34),(270,87),(31,145),(299,177),(94,22),(222,55)):
        d.point((x,y), fill=P["lavender"]); d.point((x+1,y), fill=P["lavender"])
    text(d, (13, 10), title, "gold" if "error" not in scene else "rose")
    text(d, (307, 10), "A1B2…C3D4", "lavender", "ra")

    if scene.startswith("home"):
        if "missing-profile" in slug:
            unknown_profile(d, (24, 62, 136, 178))
        else:
            art = sprite("merle", 124); im.alpha_composite(art, (18, 58))
        d.rounded_rectangle((162,52,307,179), 10, fill=P["panel"], outline=P["line"], width=2)
        draw_heart(d,174,68); text(d,(188,67),"100", "cream")
        draw_bolt(d,225,66); text(d,(239,67),"0", "cream")
        draw_friends(d,174,91); text(d,(190,91),"65535", "cream")
        text(d,(174,139),"BATTERY --", "muted")
    elif scene == "peer-select":
        d.rounded_rectangle((18,39,302,194), 10, fill=P["panel"], outline=P["line"], width=2)
        labels = ["A1B2…C3D4  ONLINE"] if "max" not in slug else [f"A1B2{i:02X}00…C3D4{i:02X}FF  " + ("BUSY" if i%3==0 else "ONLINE") for i in range(8)]
        for i,label in enumerate(labels):
            y=50+i*17; fill="ink" if i==0 else "cream"
            if i==0: d.rounded_rectangle((27,y-3,293,y+13),3,fill=P["gold"],outline=P["cream"],width=2)
            text(d,(34,y),label,fill)
    elif scene in ("outgoing-pending", "incoming-greet"):
        a=sprite("merle",72); im.alpha_composite(a,(24,78))
        if "missing-profile" in edge or "UNKNOWN" in title:
            unknown_profile(d, (230, 82, 296, 150))
        else:
            b=sprite("tex",72); im.alpha_composite(b,(224,78))
        d.line((101,111,219,111),fill=P["gold"],width=2)
        d.ellipse((151,102,169,120),fill=P["gold"])
        sec="00" if "zero" in edge else "15"
        text(d,(160,135),sec+" SEC","cream","ma")
        d.rounded_rectangle((66,153,254,165),6,outline=P["line"],width=2); d.rectangle((69,156,245 if sec=="15" else 69,162),fill=P["gold"])
    elif scene.startswith("result"):
        d.rounded_rectangle((34,50,286,183),28,fill=P["panel"],outline=P["lavender"],width=2)
        if "missing-profile" in slug or scene == "result-other":
            unknown_profile(d, (125, 64, 195, 136))
            identity = "UNKNOWN" if "missing-profile" in slug else "A1B2...C3D4"
        else:
            art=sprite("tex",60); im.alpha_composite(art,(130,64))
            identity = "A1B2C3D4...E5F60708" if "collision-id" in slug else "A1B2...C3D4"
        text(d,(160,139),identity,"lavender","ma")
        line="MOOD +5 / FRIEND +1" if scene=="result-accepted" else "NO STATE CHANGE"
        text(d,(160,160),line,"green" if scene=="result-accepted" else "muted","ma")
    elif scene == "world-mood-boost":
        d.polygon(((126,38),(194,38),(229,183),(91,183)),fill="#3A2C58")
        art=sprite("merle",90); im.alpha_composite(art,(115,78))
        text(d,(160,174),"MOOD +10","green","ma")
    else:
        d.rectangle((34,46,286,184),fill=P["panel"],outline=P["rose"],width=2)
        d.rectangle((34,46,55,184),fill=P["rose"])
        text(d,(170,88),title,"cream","ma"); text(d,(170,121),"CANCEL / DISMISS","rose","ma")

    # fixed physical hint rail and persistent two-pixel focus.
    d.rectangle((0,207,319,239),fill=P["ink"])
    if scene == "incoming-greet":
        if "cancel-pressed" in slug:
            d.rectangle((8,212,151,234),outline=P["muted"],width=1)
            text(d,(16,219),"SELECT / ACCEPT","cream")
            d.rectangle((169,214,312,236),fill=P["gold"],outline=P["cream"],width=2)
            text(d,(177,221),"CANCEL / REJECT","ink")
        else:
            d.rectangle((8,212,151,234),fill=P["gold"],outline=P["cream"],width=2)
            text(d,(16,219),"SELECT / ACCEPT","ink")
            d.rectangle((169,212,312,234),outline=P["muted"],width=1)
            text(d,(177,219),"CANCEL / REJECT","cream")
    elif scene == "peer-select":
        d.rectangle((8,212,151,234),fill=P["gold"],outline=P["cream"],width=2)
        text(d,(16,219),"SELECT / GREET","ink")
        d.rectangle((169,212,312,234),outline=P["muted"],width=1)
        text(d,(177,219),"CANCEL / BACK","cream")
    elif scene == "home-connected" and "zero" not in slug:
        d.rectangle((8,212,188,234),fill=P["gold"],outline=P["cream"],width=2)
        text(d,(16,219),"SELECT / CHOOSE PEER","ink")
    elif scene.startswith("result") or scene in ("world-mood-boost","protocol-error"):
        d.rectangle((149,212,312,234),fill=P["gold"],outline=P["cream"],width=2)
        text(d,(160,219),"CANCEL / DISMISS","ink")
    else:
        text(d,(12,219),"NO ACTION", "muted")
    return im


def sheet(scene, slug, title, edge, actions):
    action_text = {
        "none":"No action; no focused control.",
        "select":"SELECT at [8,212,180,22]; 2 px outline and gold fill; pressed moves down 2 px and loses shadow.",
        "select-cancel":"SELECT [8,212,143,22] and CANCEL [169,212,143,22]; focused uses a 2 px outline and gold fill; pressed moves down 2 px, inverts text, and loses shadow.",
        "dismiss":"CANCEL / DISMISS at [149,212,163,22]; SELECT also dismisses result presentations where allowed. Focus uses a persistent 2 px outline and gold fill; pressed moves down 2 px and loses shadow."
    }[actions]
    countdown = "[66,153,188,12], supplied 0..15 seconds, numeric label centered at y=135." if scene in ("incoming-greet","outgoing-pending") else "Not present."
    return f"""# {slug}

Implementation-independent target for `{scene}`; edge fixture: **{edge}**.

## Bounds
Canvas [0,0,320,240]; safe margin 13 px; title [13,10,294,19]; content [13,38,294,158]; physical hint rail [0,207,320,33]. All coordinates are x,y,w,h device pixels.

## Typography
Intended LVGL fonts: Montserrat Medium 16 for scene title (line 19, max 28 glyphs); Montserrat 14 for primary values (line 17, max 26); Montserrat 12 for metadata (line 15, max 34); Montserrat 10 for critical hints (line 13, max 30). Pillow default is only a bounded visual stand-in. Left aligned unless the render centers a value.

## Focus and pressed states
{action_text} Focus persists until scene exit or directional change. Disabled actions have no focus and use muted text.

## Truncation
IDs use `A1B2…C3D4`; the ellipsis is a three-dot LVGL primitive because the bundled font omits U+2026. Visible collisions expand both labels to first four and last four bytes. One-line labels clip inside their bounds; fixed copy never wraps. A valid unknown profile keeps its bounded ID beside an unknown silhouette. An absent interaction participant shows UNKNOWN and no stale ID. Maximum peer rows: 8.

## Countdown
{countdown}

## Animation and dirty rectangle
Optional sparkle [151,102,18,18] (324 px), 4 frames at 8 fps; ambient mote [270,80,12,12] (144 px), 6 frames at 10 fps. Never exceed 7,680 px per frame. On interruption, stop immediately and render the final static frame. Static fallback is the supplied PNG.

## Edge coverage
This fixture covers {edge}. Package companions collectively cover zero/min/max values, local/known/unknown profiles, eight peers, missing profile, collision-expanded IDs, countdown 15/0, focus/pressed states, results, error codes 0x0001/0x0010/unknown, and sequence gap. Values outside bounds clamp before presentation.

## Visual diff
Mask: glyph interiors and sprite pixels, because Pillow's stand-in font and source-art rasterization are not LVGL output. Component bounds, focus outlines, rail geometry, and flat palette regions outside those masks are exact. Outside masks, per-channel absolute difference <= 8 with at most 0.5% differing pixels. This target is separate from implementation goldens and does not approve them.
"""


def matrix():
    rows=[]
    for scene,slug,title,edge,actions in VARIANTS:
        rows.append(f"| `{scene}` | `{slug}.png` | {edge} | {actions} |")
    return """# Corrected 320×240 scene matrix

These raw RGBA targets are design inputs, not LVGL output and not implementation goldens. All identity labels are local profile mappings or bounded Oma IDs. Inputs are six physical keys; SELECT and CANCEL are always named explicitly.

| Scene | Reference | Coverage | Physical action |
|---|---|---|---|
"""+"\n".join(rows)+"\n"


def generate():
    SCREENS.mkdir(parents=True, exist_ok=True)
    tokens={"display":{"width":320,"height":240,"format":"RGBA"},"palette":P,"spacing":{"safe":13,"rail_y":207,"rail_h":33},"fonts":{"critical":{"lvgl":"lv_font_montserrat_10","size":10,"line_height":13},"metadata":{"lvgl":"lv_font_montserrat_12","size":12,"line_height":15},"body":{"lvgl":"lv_font_montserrat_14","size":14,"line_height":17},"title":{"lvgl":"lv_font_montserrat_16","size":16,"line_height":19},"reference_stand_in":"Pillow default bitmap font"},"focus":{"outline_px":2,"pressed":"fill inversion"},"animation":{"max_dirty_pixels":7680,"max_fps":20,"full_screen":"scene entry/exit only"},"id":{"short":"A1B2…C3D4","collision":"A1B2C3D4…E5F60708"}}
    (SPEC/"tokens.json").write_text(json.dumps(tokens,indent=2)+"\n")
    (SPEC/"scene-matrix.md").write_text(matrix())
    entries=[]
    for scene,slug,title,edge,actions in VARIANTS:
        png=SCREENS/f"{slug}.png"; md=SCREENS/f"{slug}.md"
        draw_reference(scene,slug,title,edge).save(png,format="PNG",optimize=False)
        md.write_text(sheet(scene,slug,title,edge,actions))
        entries.append({"scene":scene,"variant":slug,"png":f"screens/{slug}.png","sheet":f"screens/{slug}.md"})
    manifest={"schema":1,"authority":"independent visual targets; never implementation goldens","screens":entries}
    (SPEC/"manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")
    paths=[SPEC/"tokens.json",SPEC/"scene-matrix.md",SPEC/"manifest.json",*sorted(SCREENS.glob("*"))]
    lines=[f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(SPEC)}" for p in paths]
    (SPEC/"MANIFEST.sha256").write_text("\n".join(lines)+"\n")


def safe_spec_path(value, errors):
    if not isinstance(value, str) or not value:
        errors.append("invalid visual spec path")
        return None
    relative = Path(value)
    if relative.is_absolute() or ".." in relative.parts:
        errors.append(f"unsafe visual spec path: {value}")
        return None
    candidate = (SPEC / relative).resolve()
    try:
        candidate.relative_to(SPEC.resolve())
    except ValueError:
        errors.append(f"unsafe visual spec path: {value}")
        return None
    return candidate


def verify():
    errors=[]
    required=[SPEC/"tokens.json",SPEC/"scene-matrix.md",SPEC/"manifest.json",SPEC/"MANIFEST.sha256"]
    for p in required:
        if not p.is_file(): errors.append(f"missing {p.relative_to(ROOT)}")
    if errors: return errors
    try: data=json.loads((SPEC/"manifest.json").read_text())
    except Exception as e: return [f"manifest invalid: {e}"]
    screens = data.get("screens", [])
    if not isinstance(screens, list):
        return ["manifest screens must be a list"]
    if len(screens) < 20: errors.append("fewer than 20 scene/edge targets")
    expected_hash_paths = {"tokens.json", "scene-matrix.md", "manifest.json"}
    for entry in screens:
        if not isinstance(entry, dict):
            errors.append("invalid screen entry")
            continue
        for key in ("png","sheet"):
            value = entry.get(key)
            path = safe_spec_path(value, errors)
            if isinstance(value, str):
                expected_hash_paths.add(value)
            if path is None or not path.is_file():
                errors.append(f"missing {value}")
        png_value = entry.get("png")
        png = safe_spec_path(png_value, errors)
        if png is not None and png.is_file():
            with Image.open(png) as image:
                if image.size!=(W,H) or image.mode!="RGBA":
                    errors.append(
                        f"bad raw image {png_value}: {image.mode} {image.size}"
                    )

    declared_hashes = {}
    for line in (SPEC/"MANIFEST.sha256").read_text().splitlines():
        match=re.fullmatch(r"([0-9a-f]{64})  (.+)",line)
        if not match:
            errors.append(f"invalid hash line: {line}")
            continue
        value = match.group(2)
        if value in declared_hashes:
            errors.append(f"duplicate hash path: {value}")
            continue
        declared_hashes[value] = match.group(1)
        path = safe_spec_path(value, errors)
        if path is None or not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest()!=match.group(1):
            errors.append(f"hash mismatch: {value}")
    declared_paths = set(declared_hashes)
    if declared_paths != expected_hash_paths:
        missing = sorted(expected_hash_paths - declared_paths)
        extra = sorted(declared_paths - expected_hash_paths)
        if missing:
            errors.append(f"hash manifest missing: {', '.join(missing)}")
        if extra:
            errors.append(f"hash manifest has unexpected paths: {', '.join(extra)}")
    return errors


def main():
    ap=argparse.ArgumentParser(); ap.add_argument("--generate",action="store_true")
    args=ap.parse_args()
    if args.generate: generate()
    errors=verify()
    if errors:
        print("visual spec: FAIL"); print("\n".join(f"- {e}" for e in errors)); return 1
    count=len(json.loads((SPEC/"manifest.json").read_text())["screens"])
    print(f"visual spec: PASS ({count} targets, 320x240 RGBA, hashes verified)")
    return 0

if __name__=="__main__": sys.exit(main())
