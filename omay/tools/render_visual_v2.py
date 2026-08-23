#!/usr/bin/env python3
"""Generate and verify the three exact 320x240 Night Signal tracer references."""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OMAY = Path(__file__).resolve().parents[1]
REPO = OMAY.parent
V2 = OMAY / "reference" / "visual-v2"
SCREENS = V2 / "screens"
DIMENSIONS = V2 / "dimensions"
SPRITES = REPO / "sprites"
W, H = 320, 240
SCENES = (
    "home-disconnected",
    "home-connected",
    "peer-select",
    "outgoing-pending",
    "incoming-greet",
    "result-accepted",
    "result-rejected",
    "result-other",
    "world-mood-boost",
    "protocol-error",
)

P = {
    "void": "#080415",
    "night": "#10082b",
    "stage": "#1b1040",
    "raised": "#2a1857",
    "faint": "#35236a",
    "muted": "#8f7ad6",
    "lavender": "#cdbfff",
    "cream": "#f3edff",
    "gold": "#f2c14e",
    "gold2": "#ffda72",
    "rose": "#ff5c7a",
    "rose_dark": "#7c1736",
    "green": "#7ee0a3",
    "ink": "#10082b",
    "cyan": "#6ee7e7",
}

FONT_UI = Path("/System/Library/Fonts/SFCompact.ttf")
FONT_MONO = Path("/System/Library/Fonts/SFNSMono.ttf")
FONT_ROUNDED = Path("/System/Library/Fonts/Supplemental/Arial Rounded Bold.ttf")

STARS = (
    (11, 58, 1), (29, 37, 1), (48, 204, 1), (69, 48, 1),
    (88, 31, 1), (111, 212, 1), (137, 58, 2), (159, 38, 1),
    (183, 199, 1), (205, 49, 1), (226, 184, 1), (247, 34, 2),
    (271, 194, 1), (294, 61, 1), (308, 170, 1),
)


def font(size: int, *, mono: bool = False, rounded: bool = False):
    source = FONT_MONO if mono else FONT_ROUNDED if rounded else FONT_UI
    try:
        return ImageFont.truetype(str(source), size=size)
    except OSError:
        return ImageFont.load_default()


def rgb(value: str):
    value = value.lstrip("#")
    return tuple(int(value[index:index + 2], 16) for index in (0, 2, 4))


def blend(first, second, amount: float):
    return tuple(round(a * (1.0 - amount) + b * amount) for a, b in zip(first, second))


def make_background(error: bool = False) -> Image.Image:
    top = rgb("#140611" if error else P["void"])
    bottom = rgb("#26081c" if error else P["night"])
    image = Image.new("RGBA", (W, H), (*top, 255))
    draw = ImageDraw.Draw(image)
    for y in range(H):
        color = blend(top, bottom, y / (H - 1))
        draw.line((0, y, W - 1, y), fill=(*color, 255))
    if not error:
        for x, y, size in STARS:
            color = P["muted"] if size == 2 else P["faint"]
            draw.ellipse((x, y, x + size, y + size), fill=color)
    return image


def composite_primitives(image: Image.Image, painter) -> None:
    overlay = Image.new("RGBA", image.size, (0, 0, 0, 0))
    painter(ImageDraw.Draw(overlay, "RGBA"))
    image.alpha_composite(overlay)


def text(draw, xy, value, size, color="cream", *, anchor=None, mono=False, rounded=False):
    draw.text(
        xy,
        value,
        font=font(size, mono=mono, rounded=rounded),
        fill=P[color] if color in P else color,
        anchor=anchor,
    )


def load_sprite(profile: str, size: int) -> Image.Image:
    source = SPRITES / profile / "idle1.png"
    opened = Image.open(source)
    if opened.mode == "RGBA":
        image = opened.copy()
    elif profile == "oma_dwarf":
        source_rgb = opened.convert("RGB")
        image = Image.new("RGBA", source_rgb.size)
        raw = source_rgb.tobytes()
        image.putdata([
            (
                raw[offset],
                raw[offset + 1],
                raw[offset + 2],
                0 if max(raw[offset:offset + 3]) <= 8 else 255,
            )
            for offset in range(0, len(raw), 3)
        ])
    else:
        image = opened.convert("RGBA")
    bounds = image.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError(f"sprite has no visible pixels: {source}")
    image = image.crop(bounds)
    image.thumbnail((size, size), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    canvas.alpha_composite(image, ((size - image.width) // 2, size - image.height))
    return canvas


def draw_header(draw, title: str, status: str, status_color: str = "green") -> None:
    text(draw, (12, 7), "NIGHT SIGNAL", 8, "muted")
    text(draw, (12, 17), title, 19, "cream", rounded=True)
    draw.ellipse((276, 12, 281, 17), fill=P[status_color])
    text(draw, (308, 9), status, 9, status_color, anchor="ra")


def sigil_points(identity: bytes, x: int, y: int):
    points = []
    for index in range(5):
        px = x + 2 + identity[index * 2] % 19
        py = y + 2 + identity[index * 2 + 1] % 19
        points.append((px, py))
    return points


def draw_sigil(draw, identity: bytes, x: int, y: int, color="gold", fractured=False):
    points = sigil_points(identity, x, y)
    for index in range(len(points) - 1):
        if fractured and index == 2:
            continue
        draw.line((*points[index], *points[index + 1]), fill=P[color], width=1)
    for index, (px, py) in enumerate(points):
        radius = 2 if index == 0 else 1
        draw.ellipse((px - radius, py - radius, px + radius, py + radius), fill=P[color])
    return points


def draw_weather(image: Image.Image, center=(75, 126), mood=72, energy=61):
    cx, cy = center
    warmth = mood / 100.0
    weather = "gold" if warmth >= 0.5 else "muted"
    ray_count = 1 + min(2, energy // 34)

    def painter(draw):
        for radius, alpha in ((39, 50), (32, 70), (26, 90)):
            draw.arc(
                (cx - radius, cy - radius, cx + radius, cy + radius),
                start=198,
                end=342,
                fill=(*rgb(P[weather]), alpha),
                width=1,
            )
        for index in range(ray_count):
            angle = math.radians(215 + index * 48)
            inner = 34
            outer = 43
            draw.line(
                (
                    cx + math.cos(angle) * inner,
                    cy + math.sin(angle) * inner,
                    cx + math.cos(angle) * outer,
                    cy + math.sin(angle) * outer,
                ),
                fill=(*rgb(P["gold2"]), 170),
                width=2,
            )
    composite_primitives(image, painter)


def draw_heart(draw, x, y, color="gold2"):
    draw.polygon(
        ((x, y + 3), (x + 3, y), (x + 7, y + 2), (x + 11, y),
         (x + 14, y + 3), (x + 14, y + 7), (x + 7, y + 14), (x, y + 7)),
        fill=P[color],
    )


def draw_bolt(draw, x, y, color="gold2"):
    draw.polygon(
        ((x + 7, y), (x + 1, y + 9), (x + 6, y + 9),
         (x + 3, y + 17), (x + 14, y + 6), (x + 9, y + 6)),
        fill=P[color],
    )


def draw_friends(draw, x, y, color="gold2"):
    draw.ellipse((x, y, x + 6, y + 6), fill=P[color])
    draw.ellipse((x + 9, y, x + 15, y + 6), fill=P[color])
    draw.rounded_rectangle((x - 2, y + 8, x + 7, y + 16), 3, fill=P[color])
    draw.rounded_rectangle((x + 8, y + 8, x + 17, y + 16), 3, fill=P[color])


def stat_cluster(draw, kind: str, x: int, y: int, value: str, label: str):
    if kind == "heart":
        draw_heart(draw, x, y + 1)
    elif kind == "bolt":
        draw_bolt(draw, x, y)
    else:
        draw_friends(draw, x, y)
    text(draw, (x + 23, y - 4), value, 19, "cream", rounded=True)
    text(draw, (x + 23, y + 17), label, 9, "muted")


def draw_key_legend(draw, box, key: str, action: str, accent="gold", primary=True):
    x1, y1, x2, y2 = box
    shadow = 2
    draw.rounded_rectangle((x1, y1 + shadow, x2, y2 + shadow), 6, fill=P["ink"])
    draw.rounded_rectangle(
        box,
        6,
        fill=P[accent] if primary else P["night"],
        outline=P[accent],
        width=1,
    )
    key_width = 54 if key == "SELECT" else 58
    draw.rounded_rectangle(
        (x1 + 4, y1 + 4, x1 + key_width, y2 - 4),
        4,
        fill=P["ink"] if primary else P["raised"],
    )
    text(draw, (x1 + 8, (y1 + y2) // 2), key, 8, "gold2" if accent == "gold" else "rose", anchor="lm")
    text(
        draw,
        (x1 + key_width + 7, (y1 + y2) // 2 - 1),
        action,
        10,
        "ink" if primary else "cream",
        anchor="lm",
        rounded=True,
    )


def render_home() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Omay", "LINKED")
    draw_weather(image, center=(76, 125), mood=72, energy=61)
    draw = ImageDraw.Draw(image, "RGBA")
    hero = load_sprite("oma_dwarf", 132)
    image.alpha_composite(hero, (10, 62))

    # Signal tether and beacon: one diagonal visual event rather than a panel.
    draw.line((126, 124, 259, 58), fill=P["faint"], width=1)
    for px, py in ((158, 108), (194, 90), (229, 73)):
        draw.ellipse((px - 2, py - 2, px + 2, py + 2), fill=P["gold"])
    for radius, color in ((17, "faint"), (10, "muted"), (4, "gold2")):
        draw.ellipse((270 - radius, 53 - radius, 270 + radius, 53 + radius), outline=P[color], width=2 if radius == 4 else 1)

    stat_cluster(draw, "heart", 170, 72, "72", "MOOD")
    stat_cluster(draw, "bolt", 222, 112, "61", "ENERGY")
    stat_cluster(draw, "friends", 171, 151, "12", "FRIENDS")

    identity = bytes.fromhex("A0A102030405060708090A0B0C0DAEAF")
    draw_sigil(draw, identity, 157, 181, "lavender")
    text(draw, (188, 182), "A0A1…AEAF", 10, "lavender", mono=True)
    text(draw, (188, 196), "your signal", 8, "muted")
    draw_key_legend(draw, (199, 210, 312, 234), "SELECT", "Peers", "gold", True)
    return image


def render_home_disconnected() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Omay", "OFFLINE", "muted")
    draw_weather(image, center=(76, 125), mood=72, energy=34)
    draw = ImageDraw.Draw(image, "RGBA")
    image.alpha_composite(load_sprite("oma_dwarf", 132), (10, 62))

    def offline_veil(veil_draw):
        veil_draw.polygon(
            ((139, 30), (320, 30), (320, 207), (171, 207)),
            fill=(*rgb(P["void"]), 56),
        )
    composite_primitives(image, offline_veil)
    draw = ImageDraw.Draw(image, "RGBA")

    # The same home stage remains, but its signal is visibly interrupted.
    segments = ((126, 124, 156, 109), (170, 102, 198, 88), (216, 79, 238, 68))
    for segment in segments:
        draw.line(segment, fill=P["muted"], width=1)
    for radius, color in ((17, "faint"), (10, "faint"), (3, "muted")):
        draw.ellipse((270 - radius, 53 - radius, 270 + radius, 53 + radius), outline=P[color], width=1)
    draw.line((258, 41, 282, 65), fill=P["rose_dark"], width=1)

    stat_cluster(draw, "heart", 170, 72, "72", "MOOD")
    stat_cluster(draw, "bolt", 222, 112, "61", "ENERGY")
    stat_cluster(draw, "friends", 171, 151, "12", "FRIENDS")
    identity = bytes.fromhex("A0A102030405060708090A0B0C0DAEAF")
    draw_sigil(draw, identity, 157, 181, "lavender")
    text(draw, (188, 182), "A0A1…AEAF", 10, "lavender", mono=True)
    text(draw, (188, 196), "Omaway offline", 8, "muted")
    text(draw, (304, 221), "waiting for signal", 9, "muted", anchor="ra")
    return image


def render_peer_select() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Tune a signal", "2 / 8", "gold")
    selected_id = bytes.fromhex("101112131415161718191A1B1C1D1E1F")
    draw_sigil(draw, selected_id, 46, 44, "gold")
    image.alpha_composite(load_sprite("oma_sapo", 96), (18, 65))
    draw = ImageDraw.Draw(image, "RGBA")
    text(draw, (66, 164), "1011…1E1F", 10, "gold", anchor="ma", mono=True)
    draw.ellipse((41, 181, 46, 186), fill=P["green"])
    text(draw, (51, 178), "ONLINE", 9, "green")

    # A three-peer viewport, but no enclosing settings panel.
    rows = (
        (66, "A0A1…AEAF", "YOU", "muted"),
        (105, "1011…1E1F", "ONLINE", "gold"),
        (144, "3031…3E3F", "BUSY", "lavender"),
    )
    for y, peer_id, presence, color in rows:
        if y == 105:
            draw.line((145, y - 8, 307, y - 8), fill=P["gold"], width=2)
            draw.line((145, y + 22, 307, y + 22), fill=P["gold"], width=2)
            draw.ellipse((137, y + 2, 143, y + 8), fill=P["gold2"])
        else:
            draw.line((151, y + 22, 300, y + 22), fill=P["faint"], width=1)
        text(draw, (154, y - 2), peer_id, 11, color, mono=True)
        text(draw, (154, y + 13), presence, 8, color)
    text(draw, (304, 177), "▲  UP   DOWN  ▼", 8, "muted", anchor="ra")
    draw_key_legend(draw, (8, 209, 151, 234), "SELECT", "Greet", "gold", True)
    draw_key_legend(draw, (169, 209, 312, 234), "CANCEL", "Back", "rose", False)
    return image


def render_outgoing() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Greet sent", "SENDING", "gold")
    image.alpha_composite(load_sprite("oma_dwarf", 76), (24, 83))
    image.alpha_composite(load_sprite("oma_carpincho", 76), (220, 62))
    draw = ImageDraw.Draw(image, "RGBA")

    # Directional signal arc separates this waiting state from the incoming duel.
    p0, p1, p2 = (91, 120), (160, 52), (235, 104)
    points = []
    for step in range(17):
        t = step / 16
        x = round((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t ** 2 * p2[0])
        y = round((1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t ** 2 * p2[1])
        points.append((x, y))
    draw.line(points, fill=P["faint"], width=2)
    for index in (3, 7, 11, 15):
        px, py = points[index]
        draw.ellipse((px - 2, py - 2, px + 2, py + 2), fill=P["gold2"])
    draw.polygon(((227, 96), (239, 103), (227, 109)), fill=P["gold"])
    draw.ellipse((144, 70, 176, 102), fill=P["ink"], outline=P["gold"], width=2)
    text(draw, (160, 77), "09", 15, "cream", anchor="ma", rounded=True)
    text(draw, (160, 94), "SEC", 7, "gold", anchor="ma")

    remote_id = bytes.fromhex("303132333435363738393A3B3C3D3E3F")
    draw_sigil(draw, remote_id, 266, 39, "gold")
    text(draw, (62, 165), "YOU", 9, "muted", anchor="ma")
    text(draw, (258, 150), "3031…3E3F", 9, "gold", anchor="ma", mono=True)
    text(draw, (160, 185), "waiting for reply", 10, "lavender", anchor="ma")
    return image


def render_incoming() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Incoming greet", "GREET", "gold")

    # Bilateral stage: two Omas face across one signal node.
    draw.line((93, 118, 227, 118), fill=P["faint"], width=2)
    draw.line((103, 118, 137, 118), fill=P["gold"], width=2)
    draw.line((183, 118, 217, 118), fill=P["gold"], width=2)
    for x in (112, 130, 190, 208):
        draw.ellipse((x - 2, 116, x + 2, 120), fill=P["gold2"])

    # Central countdown node uses depth, not a generic progress card.
    draw.ellipse((135, 91, 185, 141), fill=P["ink"], outline=P["faint"], width=3)
    draw.ellipse((140, 96, 180, 136), fill=P["stage"], outline=P["gold"], width=2)
    text(draw, (160, 101), "09", 21, "cream", anchor="ma", rounded=True)
    text(draw, (160, 125), "SEC", 8, "gold", anchor="ma")

    local = load_sprite("oma_dwarf", 76)
    remote = load_sprite("oma_sapo", 76)
    image.alpha_composite(local, (28, 72))
    image.alpha_composite(remote, (216, 72))
    draw = ImageDraw.Draw(image, "RGBA")

    local_id = bytes.fromhex("A0A102030405060708090A0B0C0DAEAF")
    remote_id = bytes.fromhex("101112131415161718191A1B1C1D1E1F")
    draw_sigil(draw, local_id, 42, 45, "lavender")
    draw_sigil(draw, remote_id, 254, 45, "gold")
    text(draw, (66, 158), "YOU", 9, "muted", anchor="ma")
    text(draw, (66, 172), "A0A1…AEAF", 9, "lavender", anchor="ma", mono=True)
    text(draw, (254, 158), "NEARBY OMA", 9, "muted", anchor="ma")
    text(draw, (254, 172), "1011…1E1F", 9, "gold", anchor="ma", mono=True)

    draw_key_legend(draw, (8, 209, 151, 234), "SELECT", "Accept", "gold", True)
    draw_key_legend(draw, (169, 209, 312, 234), "CANCEL", "Reject", "rose", False)
    return image


def render_result_accepted() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Greet accepted", "+5  +1", "green")

    # One bright halo replaces the generic result card.
    for radius, color in ((58, "faint"), (47, "raised"), (37, "stage")):
        draw.ellipse((104 - radius, 116 - radius, 104 + radius, 116 + radius), fill=P[color] if radius < 58 else None, outline=P["gold"] if radius == 58 else P[color], width=2 if radius == 58 else 1)
    image.alpha_composite(load_sprite("oma_sapo", 92), (58, 64))
    draw = ImageDraw.Draw(image, "RGBA")
    draw.line((151, 116, 191, 116), fill=P["gold"], width=2)
    for x in (161, 178):
        draw.ellipse((x - 2, 114, x + 2, 118), fill=P["gold2"])
    stat_cluster(draw, "heart", 196, 82, "+5", "MOOD")
    stat_cluster(draw, "friends", 196, 131, "+1", "FRIEND")
    text(draw, (104, 172), "1011…1E1F", 9, "lavender", anchor="ma", mono=True)
    text(draw, (104, 188), "a new signal held", 9, "muted", anchor="ma")
    draw_key_legend(draw, (187, 209, 312, 234), "CANCEL", "Dismiss", "gold", True)
    return image


def render_result_rejected() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Greet rejected", "NO CHANGE", "muted")

    # A collapsed echo and broken thread make rejection quieter, not erroneous.
    draw.arc((23, 55, 167, 199), 45, 315, fill=P["muted"], width=2)
    draw.arc((39, 71, 151, 183), 70, 290, fill=P["faint"], width=2)
    draw.line((151, 117, 181, 117), fill=P["faint"], width=2)
    draw.line((191, 117, 215, 117), fill=P["faint"], width=2)
    draw.line((181, 111, 191, 123), fill=P["muted"], width=1)
    image.alpha_composite(load_sprite("oma_carpincho", 88), (212, 65))
    draw = ImageDraw.Draw(image, "RGBA")
    text(draw, (92, 102), "NO STATE", 15, "cream", anchor="ma", rounded=True)
    text(draw, (92, 121), "CHANGE", 15, "cream", anchor="ma", rounded=True)
    text(draw, (92, 153), "the signal faded", 9, "muted", anchor="ma")
    text(draw, (256, 168), "3031…3E3F", 9, "lavender", anchor="ma", mono=True)
    draw_key_legend(draw, (187, 209, 312, 234), "CANCEL", "Dismiss", "gold", True)
    return image


def render_result_other() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "Signal unavailable", "UNAVAILABLE", "muted")

    # Empty orbit: participant identity remains, but no invented portrait appears.
    draw.arc((82, 58, 218, 194), 15, 155, fill=P["faint"], width=2)
    draw.arc((82, 58, 218, 194), 202, 348, fill=P["faint"], width=2)
    draw.ellipse((138, 114, 162, 138), outline=P["muted"], width=2)
    draw.line((126, 105, 138, 114), fill=P["muted"], width=1)
    draw.line((162, 138, 176, 150), fill=P["muted"], width=1)
    remote_id = bytes.fromhex("505152535455565758595A5B5C5D5E5F")
    draw_sigil(draw, remote_id, 138, 83, "muted", fractured=True)
    text(draw, (150, 145), "5051…5E5F", 11, "lavender", anchor="ma", mono=True)
    text(draw, (150, 164), "no state change", 9, "muted", anchor="ma")
    text(draw, (150, 183), "signal did not arrive", 9, "muted", anchor="ma")
    draw_key_legend(draw, (187, 209, 312, 234), "CANCEL", "Dismiss", "gold", True)
    return image


def render_world() -> Image.Image:
    image = make_background()
    draw = ImageDraw.Draw(image, "RGBA")
    draw_header(draw, "World mood boost", "+10 MOOD", "green")

    # Layered moon beam forms the stage; no full-screen animated effect is needed.
    draw.polygon(((117, 31), (203, 31), (250, 207), (70, 207)), fill=P["stage"])
    draw.polygon(((132, 31), (188, 31), (218, 207), (102, 207)), fill=P["raised"])
    draw.polygon(((147, 31), (173, 31), (188, 207), (132, 207)), fill=P["faint"])
    for y in (58, 91, 132, 174):
        draw.ellipse((157, y, 163, y + 6), fill=P["gold2"])
    draw_weather(image, center=(160, 125), mood=100, energy=85)
    image.alpha_composite(load_sprite("oma_dwarf", 132), (94, 61))
    draw = ImageDraw.Draw(image, "RGBA")
    draw_heart(draw, 249, 104, "green")
    text(draw, (270, 99), "+10", 20, "green", rounded=True)
    text(draw, (270, 122), "MOOD", 8, "muted")
    draw_key_legend(draw, (187, 209, 312, 234), "CANCEL", "Dismiss", "gold", True)
    return image


def render_error() -> Image.Image:
    image = make_background(error=True)
    draw = ImageDraw.Draw(image, "RGBA")
    text(draw, (102, 7), "PROTOCOL / NIGHT SIGNAL", 8, "rose")
    text(draw, (102, 18), "Signal fault", 19, "cream", rounded=True)

    # Full-height fault tear creates a scene silhouette without a panel.
    tear = (
        (28, 0), (62, 0), (56, 27), (72, 48), (58, 73), (75, 99),
        (55, 126), (70, 151), (52, 179), (68, 207), (58, 240), (22, 240),
        (31, 211), (17, 184), (31, 153), (20, 124), (34, 96), (22, 68),
        (35, 39),
    )
    draw.polygon(tear, fill=P["rose_dark"])
    draw.line(tear + (tear[0],), fill=P["rose"], width=2)
    for x, y in ((79, 52), (67, 84), (83, 132), (71, 187)):
        draw.polygon(((x, y), (x + 7, y + 3), (x + 1, y + 8)), fill=P["rose"])

    text(draw, (104, 65), "EXACT CODE", 8, "muted")
    text(draw, (102, 76), "0x0005", 28, "rose", mono=True)
    text(draw, (104, 116), "INVALID CRC", 14, "cream")
    draw.line((104, 141, 242, 141), fill=P["rose_dark"], width=2)
    text(draw, (104, 150), "signal rejected", 9, "muted")

    broken_id = bytes.fromhex("A0A102030405060708090A0B0C0DAEAF")
    draw_sigil(draw, broken_id, 252, 72, "rose", fractured=True)
    draw.line((246, 103, 286, 103), fill=P["rose_dark"], width=1)
    text(draw, (268, 109), "FAULT", 8, "rose", anchor="ma")

    draw_key_legend(draw, (187, 209, 312, 234), "CANCEL", "Dismiss", "rose", False)
    return image


def draw_dimensions(scene: str, source: Image.Image) -> Image.Image:
    image = source.copy()

    def dim(draw):
        draw.rectangle((0, 0, W, H), fill=(8, 4, 21, 125))
    composite_primitives(image, dim)
    draw = ImageDraw.Draw(image, "RGBA")
    boxes = {
        "home-disconnected": (
            ((8, 30, 148, 207), "hero 132"),
            ((160, 62, 304, 180), "stat orbit"),
            ((151, 177, 304, 207), "offline identity"),
        ),
        "home-connected": (
            ((8, 30, 148, 207), "hero 132"),
            ((160, 62, 304, 180), "stat orbit"),
            ((151, 177, 250, 207), "sigil 24"),
            ((199, 210, 312, 234), "SELECT"),
        ),
        "peer-select": (
            ((18, 44, 114, 195), "selected peer"),
            ((137, 58, 308, 188), "3-row viewport"),
            ((8, 209, 151, 234), "SELECT"),
            ((169, 209, 312, 234), "CANCEL"),
        ),
        "outgoing-pending": (
            ((20, 65, 105, 176), "local"),
            ((215, 42, 302, 165), "remote"),
            ((88, 48, 242, 132), "signal arc"),
            ((140, 66, 180, 106), "countdown"),
        ),
        "incoming-greet": (
            ((24, 66, 108, 180), "local"),
            ((212, 66, 296, 180), "remote"),
            ((135, 91, 185, 141), "countdown 50"),
            ((8, 209, 151, 234), "SELECT"),
            ((169, 209, 312, 234), "CANCEL"),
        ),
        "result-accepted": (
            ((43, 55, 165, 194), "bright halo"),
            ((188, 72, 302, 174), "positive deltas"),
            ((187, 209, 312, 234), "CANCEL"),
        ),
        "result-rejected": (
            ((20, 48, 181, 200), "collapsed echo"),
            ((207, 58, 306, 183), "participant"),
            ((187, 209, 312, 234), "CANCEL"),
        ),
        "result-other": (
            ((75, 52, 225, 198), "empty orbit"),
            ((126, 80, 177, 132), "broken sigil"),
            ((187, 209, 312, 234), "CANCEL"),
        ),
        "world-mood-boost": (
            ((70, 30, 250, 207), "moon beam"),
            ((94, 58, 226, 207), "hero 132"),
            ((242, 96, 309, 142), "+10 mood"),
            ((187, 209, 312, 234), "CANCEL"),
        ),
        "protocol-error": (
            ((17, 0, 83, 240), "fault tear"),
            ((98, 16, 246, 178), "exact error"),
            ((247, 68, 291, 124), "broken sigil"),
            ((187, 209, 312, 234), "CANCEL"),
        ),
    }[scene]
    for box, label in boxes:
        draw.rectangle(box, outline=P["cyan"], width=1)
        text(draw, (box[0] + 2, box[1] + 2), label, 7, "cyan")
    draw.line((8, 30, 312, 30), fill=P["cyan"], width=1)
    draw.line((8, 207, 312, 207), fill=P["cyan"], width=1)
    text(draw, (8, 29), "stage 30…207", 7, "cyan", anchor="ls")
    return image


def direction_text() -> str:
    return """# Night Signal — Omay visual V2

Night Signal treats Omay as a magical pocket radio inhabited by small companions. A greet is a visible signal crossing a nocturnal world.

## Composition grammar

- Compact identity/status header: y=0..29.
- Unboxed character-led stage: y=30..207.
- Physical key zone only: y=209..236.
- One dominant shape per scene: hero, encounter node, or fault tear.
- Static richness first; no ambient animation is required.

## Signature additions

### Signal Sigil

A deterministic 24×24 constellation derives from the existing copied Oma ID. It is decorative identity, never authentication, and the exact compact ID remains visible.

### Mood Weather

A bounded 80×80 aura and one-to-three rays derive from authoritative mood and energy values. Exact values remain visible and the atmosphere updates only when those fields change.

## Scene decisions

- **Home disconnected/connected:** one persistent 132 px hero stage; stats orbit without a card; only the signal tether, beacon, status, and action change.
- **Peer select:** selected Oma is the protagonist beside a bounded three-row signal viewport.
- **Outgoing pending:** a directional signal arc makes waiting visually distinct from the bilateral incoming encounter.
- **Incoming greet:** two characters create tension around one countdown signal node; physical decisions occupy opposite corners.
- **Accepted/rejected/other results:** bright halo, collapsed echo, and empty orbit give each outcome a distinct silhouette.
- **World mood boost:** a layered moon beam and localized Mood Weather stage the local Oma.
- **Protocol error:** a full-height rose rupture dominates; exact name/code and one dismiss action remain clear.

These PNGs are visual targets, not production rendering and not implementation goldens. Existing sprites are reused without generating new character art.
"""


def matrix_text() -> str:
    return """# Night Signal scene matrix

| Scene | Dominant shape | Core action | Signature feature |
|---|---|---|---|
| `home-disconnected` | 132 px local Oma + broken beacon | none | dim Mood Weather + local Signal Sigil |
| `home-connected` | 132 px local Oma + live beacon | SELECT / Peers | Mood Weather + local Signal Sigil |
| `peer-select` | 96 px selected Oma + 3-row viewport | SELECT / Greet, CANCEL / Back | selected remote Signal Sigil |
| `outgoing-pending` | directional signal arc | none | remote Signal Sigil + countdown node |
| `incoming-greet` | bilateral encounter + countdown node | SELECT / Accept, CANCEL / Reject | local + remote Signal Sigils |
| `result-accepted` | bright halo | CANCEL / Dismiss | positive stat constellation |
| `result-rejected` | collapsed echo | CANCEL / Dismiss | broken signal thread |
| `result-other` | empty orbit | CANCEL / Dismiss | fractured remote Signal Sigil |
| `world-mood-boost` | layered moon beam | CANCEL / Dismiss | strong localized Mood Weather |
| `protocol-error` | full-height rose fault tear | CANCEL / Dismiss | fractured Signal Sigil |
"""


def tokens() -> dict:
    return {
        "schema_version": 1,
        "display": {"width": 320, "height": 240, "format": "RGBA"},
        "grid": {"micro": 4, "base": 8, "safe": 8},
        "stage": {"top": 30, "bottom": 207},
        "key_zone": {"top": 209, "bottom": 236, "pressed_offset": 2},
        "palette": P,
        "depth": {
            "base": "night field",
            "stage": "unboxed actor/environment",
            "raised": "one local signal node or key legend",
            "urgent": "rose rupture",
        },
        "signature": {
            "signal_sigil": {"bounds": [24, 24], "points": 5, "ambient_loop": False},
            "mood_weather": {"bounds": [80, 80], "max_rays": 3, "ambient_loop": False},
        },
        "fonts": {
            "reference_ui": str(FONT_UI),
            "reference_mono": str(FONT_MONO),
            "production_target": "bundled LVGL Montserrat bitmap hierarchy",
        },
    }


def safe_path(value: str):
    relative = Path(value)
    if relative.is_absolute() or ".." in relative.parts:
        return None
    candidate = (V2 / relative).resolve()
    try:
        candidate.relative_to(V2.resolve())
    except ValueError:
        return None
    return candidate


def generate() -> None:
    SCREENS.mkdir(parents=True, exist_ok=True)
    DIMENSIONS.mkdir(parents=True, exist_ok=True)
    renderers = {
        "home-disconnected": render_home_disconnected,
        "home-connected": render_home,
        "peer-select": render_peer_select,
        "outgoing-pending": render_outgoing,
        "incoming-greet": render_incoming,
        "result-accepted": render_result_accepted,
        "result-rejected": render_result_rejected,
        "result-other": render_result_other,
        "world-mood-boost": render_world,
        "protocol-error": render_error,
    }
    entries = []
    rendered = []
    for scene in SCENES:
        image = renderers[scene]().convert("RGBA")
        screen_path = SCREENS / f"{scene}.png"
        dimension_path = DIMENSIONS / f"{scene}.png"
        image.save(screen_path, format="PNG", optimize=False, compress_level=9)
        draw_dimensions(scene, image).save(
            dimension_path, format="PNG", optimize=False, compress_level=9
        )
        entries.append({
            "scene": scene,
            "screen": f"screens/{scene}.png",
            "dimensions": f"dimensions/{scene}.png",
            "rubric_target": 10,
        })
        rendered.append(image)

    strip = Image.new("RGBA", (640, 1360), (*rgb(P["void"]), 255))
    strip_draw = ImageDraw.Draw(strip)
    for index, (scene, image) in enumerate(zip(SCENES, rendered)):
        x = (index % 2) * 320
        y = (index // 2) * 272
        text(strip_draw, (x + 8, y + 9), scene, 10, "gold")
        strip.alpha_composite(image, (x, y + 32))
    strip.save(V2 / "contact-sheet-1x.png", format="PNG", optimize=False, compress_level=9)
    strip.resize((1280, 2720), Image.Resampling.NEAREST).save(
        V2 / "contact-sheet-2x.png", format="PNG", optimize=False, compress_level=9
    )

    (V2 / "DIRECTION.md").write_text(direction_text())
    (V2 / "tokens.json").write_text(json.dumps(tokens(), indent=2) + "\n")
    (V2 / "scene-matrix.md").write_text(matrix_text())
    (V2 / "manifest.json").write_text(
        json.dumps(
            {
                "schema_version": 1,
                "direction": "Night Signal",
                "authority": "visual concept set; not production pixels",
                "scenes": entries,
            },
            indent=2,
        ) + "\n"
    )
    paths = [
        V2 / "DIRECTION.md",
        V2 / "tokens.json",
        V2 / "scene-matrix.md",
        V2 / "manifest.json",
        V2 / "contact-sheet-1x.png",
        V2 / "contact-sheet-2x.png",
        *[SCREENS / f"{scene}.png" for scene in SCENES],
        *[DIMENSIONS / f"{scene}.png" for scene in SCENES],
    ]
    lines = [
        f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(V2)}"
        for path in paths
    ]
    (V2 / "MANIFEST.sha256").write_text("\n".join(lines) + "\n")


def verify() -> list[str]:
    errors = []
    required = (
        V2 / "DIRECTION.md",
        V2 / "tokens.json",
        V2 / "scene-matrix.md",
        V2 / "manifest.json",
        V2 / "MANIFEST.sha256",
        V2 / "contact-sheet-1x.png",
        V2 / "contact-sheet-2x.png",
    )
    for path in required:
        if not path.is_file():
            errors.append(f"missing {path.relative_to(OMAY)}")
    if errors:
        return errors
    try:
        manifest = json.loads((V2 / "manifest.json").read_text())
    except (OSError, json.JSONDecodeError) as exc:
        return [f"manifest invalid: {exc}"]
    scenes = manifest.get("scenes", [])
    if not isinstance(scenes, list) or {entry.get("scene") for entry in scenes} != set(SCENES):
        errors.append("scene set is not exact")
    expected_paths = {
        "DIRECTION.md", "tokens.json", "scene-matrix.md", "manifest.json",
        "contact-sheet-1x.png", "contact-sheet-2x.png",
    }
    for entry in scenes:
        for key in ("screen", "dimensions"):
            value = entry.get(key)
            if not isinstance(value, str):
                errors.append(f"invalid tracer {key}")
                continue
            expected_paths.add(value)
            path = safe_path(value)
            if path is None or not path.is_file():
                errors.append(f"missing or unsafe {value}")
                continue
            with Image.open(path) as image:
                if image.size != (W, H) or image.mode != "RGBA":
                    errors.append(f"invalid tracer image {value}")
    declared = {}
    for line in (V2 / "MANIFEST.sha256").read_text().splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  (.+)", line)
        if match is None:
            errors.append(f"invalid hash line: {line}")
            continue
        value = match.group(2)
        if value in declared:
            errors.append(f"duplicate hash path: {value}")
            continue
        declared[value] = match.group(1)
        path = safe_path(value)
        if path is None or not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != match.group(1):
            errors.append(f"hash mismatch: {value}")
    if set(declared) != expected_paths:
        errors.append("hash manifest path set is not exact")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--generate", action="store_true")
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if args.generate:
        generate()
    errors = verify()
    report = {
        "direction": "Night Signal",
        "scene_count": len(SCENES),
        "errors": errors,
        "pass": not errors,
    }
    print(json.dumps(report, indent=2))
    return 0 if report["pass"] else 1


if __name__ == "__main__":
    sys.exit(main())
