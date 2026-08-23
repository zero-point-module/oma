import hashlib
import json
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageChops

OMAY = Path(__file__).resolve().parents[1]
V2 = OMAY / "reference" / "visual-v2"
TOOL = OMAY / "tools" / "render_visual_v2.py"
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


def test_night_signal_tracer_package_is_complete_and_verified():
    result = subprocess.run(
        [sys.executable, str(TOOL), "--verify"],
        cwd=OMAY,
        text=True,
        capture_output=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr

    tokens = json.loads((V2 / "tokens.json").read_text())
    assert tokens["display"] == {"width": 320, "height": 240, "format": "RGBA"}
    assert tokens["grid"] == {"micro": 4, "base": 8, "safe": 8}
    assert tokens["stage"] == {"top": 30, "bottom": 207}
    assert tokens["signature"]["signal_sigil"]["bounds"] == [24, 24]
    assert tokens["signature"]["mood_weather"]["bounds"] == [80, 80]

    manifest = json.loads((V2 / "manifest.json").read_text())
    assert {entry["scene"] for entry in manifest["scenes"]} == set(SCENES)
    assert len(manifest["scenes"]) == 10

    images = []
    for scene in SCENES:
        screen = V2 / "screens" / f"{scene}.png"
        dimensions = V2 / "dimensions" / f"{scene}.png"
        with Image.open(screen) as image:
            assert image.size == (320, 240)
            assert image.mode == "RGBA"
            assert image.getchannel("A").getextrema() == (255, 255)
            images.append(image.copy())
        with Image.open(dimensions) as image:
            assert image.size == (320, 240)
            assert image.mode == "RGBA"

    assert Image.open(V2 / "contact-sheet-1x.png").size == (640, 1360)
    assert Image.open(V2 / "contact-sheet-2x.png").size == (1280, 2720)

    hashes = {
        hashlib.sha256(image.tobytes()).hexdigest() for image in images
    }
    assert len(hashes) == 10
    connected = images[SCENES.index("home-connected")].convert("RGB")
    disconnected = images[SCENES.index("home-disconnected")].convert("RGB")
    home_difference = ImageChops.difference(connected, disconnected)
    changed = sum(
        1 for pixel in home_difference.getdata() if pixel != (0, 0, 0)
    )
    assert changed > 320 * 240 * 0.05

    direction = (V2 / "DIRECTION.md").read_text()
    assert "Night Signal" in direction
    assert "Signal Sigil" in direction
    assert "Mood Weather" in direction

    expected_paths = {
        "DIRECTION.md",
        "tokens.json",
        "scene-matrix.md",
        "manifest.json",
        "contact-sheet-1x.png",
        "contact-sheet-2x.png",
        *{f"screens/{scene}.png" for scene in SCENES},
        *{f"dimensions/{scene}.png" for scene in SCENES},
    }
    declared = {}
    for line in (V2 / "MANIFEST.sha256").read_text().splitlines():
        digest, relative = line.split("  ", 1)
        assert relative not in declared
        declared[relative] = digest
        path = V2 / relative
        assert path.is_file()
        assert hashlib.sha256(path.read_bytes()).hexdigest() == digest
    assert set(declared) == expected_paths
