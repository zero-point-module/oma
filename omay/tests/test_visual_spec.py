import json
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageChops

OMAY = Path(__file__).resolve().parents[1]
SPEC = OMAY / "reference" / "spec"
VERIFIER = OMAY / "tools" / "verify_visual_spec.py"

BASE_SCENES = {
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
}


def test_visual_spec_package_is_complete_and_self_verifying():
    result = subprocess.run(
        [sys.executable, str(VERIFIER)], cwd=OMAY, text=True, capture_output=True
    )
    assert result.returncode == 0, result.stdout + result.stderr

    tokens = json.loads((SPEC / "tokens.json").read_text())
    assert tokens["display"] == {"width": 320, "height": 240, "format": "RGBA"}
    assert tokens["palette"]["void"] == "#0d0720"
    assert tokens["palette"]["gold"] == "#e8b74a"
    assert tokens["palette"]["rose"] == "#ff5c7a"
    assert tokens["fonts"]["critical"]["lvgl"] == "lv_font_montserrat_10"
    assert tokens["focus"]["outline_px"] == 2
    assert tokens["spacing"]["safe"] == 13
    assert tokens["animation"]["max_dirty_pixels"] == 7680

    manifest = json.loads((SPEC / "manifest.json").read_text())
    assert BASE_SCENES <= {entry["scene"] for entry in manifest["screens"]}
    assert len(manifest["screens"]) >= 20
    for entry in manifest["screens"]:
        png = SPEC / entry["png"]
        sheet = SPEC / entry["sheet"]
        with Image.open(png) as image:
            assert image.size == (320, 240)
            assert image.mode == "RGBA"
        text = sheet.read_text()
        for heading in (
            "## Bounds", "## Typography", "## Focus and pressed states",
            "## Truncation", "## Countdown", "## Animation and dirty rectangle",
            "## Edge coverage", "## Visual diff",
        ):
            assert heading in text
        assert "SELECT" in text or "No action" in text
        assert "touch" not in text.lower()


def test_visual_variants_encode_their_claimed_state():
    def load(name: str) -> Image.Image:
        return Image.open(SPEC / "screens" / f"{name}.png").convert("RGBA")

    home = load("home-disconnected")
    home_unknown = load("home-disconnected-missing-profile")
    assert ImageChops.difference(
        home.crop((18, 58, 142, 182)).convert("RGB"),
        home_unknown.crop((18, 58, 142, 182)).convert("RGB"),
    ).getbbox() is not None

    accepted = load("result-accepted")
    collision = load("result-accepted-collision-id")
    assert ImageChops.difference(
        accepted.crop((70, 135, 250, 180)).convert("RGB"),
        collision.crop((70, 135, 250, 180)).convert("RGB"),
    ).getbbox() is not None

    rejected = load("result-rejected")
    rejected_unknown = load("result-rejected-missing-profile")
    assert ImageChops.difference(
        rejected.crop((100, 65, 220, 160)).convert("RGB"),
        rejected_unknown.crop((100, 65, 220, 160)).convert("RGB"),
    ).getbbox() is not None

    gold = (0xE8, 0xB7, 0x4A, 0xFF)
    select_focus = load("incoming-greet-select-focus")
    cancel_pressed = load("incoming-greet-cancel-pressed")
    assert select_focus.getpixel((12, 215)) == gold
    assert cancel_pressed.getpixel((300, 218)) == gold


def test_visual_spec_contains_no_forbidden_product_semantics():
    forbidden = ("clock", "microphone", "message", "topology", "tx/rx", "retry")
    corpus = "\n".join(
        path.read_text().lower()
        for path in [SPEC / "scene-matrix.md", *sorted((SPEC / "screens").glob("*.md"))]
    )
    for term in forbidden:
        assert term not in corpus


def test_visual_spec_hash_manifest_requires_every_declared_file():
    hashes = SPEC / "MANIFEST.sha256"
    original = hashes.read_text()
    lines = original.splitlines()
    assert any(line.endswith("  tokens.json") for line in lines)
    hashes.write_text(
        "\n".join(line for line in lines if not line.endswith("  tokens.json"))
        + "\n"
    )
    try:
        result = subprocess.run(
            [sys.executable, str(VERIFIER)],
            cwd=OMAY,
            text=True,
            capture_output=True,
        )
        assert result.returncode != 0, result.stdout + result.stderr
    finally:
        hashes.write_text(original)
