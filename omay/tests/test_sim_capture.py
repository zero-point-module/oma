import os
import subprocess
from pathlib import Path

from PIL import Image, ImageChops

OMAY = Path(__file__).resolve().parents[1]
SIM = OMAY / "simulator"
BINARY = SIM / "build" / "omay-sim"


def test_simulator_captures_raw_320x240_png(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    screenshot = tmp_path / "home.png"
    environment = os.environ.copy()
    environment["SDL_VIDEODRIVER"] = "dummy"
    result = subprocess.run(
        [
            str(BINARY),
            "--scene",
            "home-disconnected",
            "--frames",
            "3",
            "--screenshot",
            str(screenshot),
        ],
        env=environment,
        text=True,
        capture_output=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    with Image.open(screenshot) as image:
        assert image.format == "PNG"
        assert image.size == (320, 240)
        assert image.mode in ("RGB", "RGBA")
        rgb = image.convert("RGB")
        assert rgb.getpixel((290, 165)) == (8, 4, 16)


def test_peer_selector_has_bounded_focus_line(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    screenshot = tmp_path / "peer-select.png"
    environment = os.environ.copy()
    environment["SDL_VIDEODRIVER"] = "dummy"
    result = subprocess.run(
        [
            str(BINARY),
            "--scene",
            "peer-select",
            "--frames",
            "30",
            "--screenshot",
            str(screenshot),
        ],
        env=environment,
        text=True,
        capture_output=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    image = Image.open(screenshot).convert("RGB")
    assert image.getpixel((152, 135)) == (238, 182, 74)
    assert image.getpixel((247, 135)) == (238, 182, 74)
    assert image.getpixel((248, 135)) == (8, 4, 32)


def test_simulator_capture_proves_pressed_control_pixels(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    normal_path = tmp_path / "incoming-normal.png"
    pressed_path = tmp_path / "incoming-cancel-pressed.png"
    environment = os.environ.copy()
    environment["SDL_VIDEODRIVER"] = "dummy"

    for path, held_key in ((normal_path, None), (pressed_path, "cancel")):
        command = [
            str(BINARY),
            "--scene",
            "incoming-greet",
            "--frames",
            "30",
            "--screenshot",
            str(path),
        ]
        if held_key is not None:
            command.extend(["--hold-key", held_key])
        result = subprocess.run(
            command, env=environment, text=True, capture_output=True
        )
        assert result.returncode == 0, result.stdout + result.stderr

    normal = Image.open(normal_path).convert("RGB")
    pressed = Image.open(pressed_path).convert("RGB")
    assert ImageChops.difference(
        normal.crop((0, 207, 320, 240)),
        pressed.crop((0, 207, 320, 240)),
    ).getbbox() is not None
    assert ImageChops.difference(
        normal.crop((0, 0, 320, 200)),
        pressed.crop((0, 0, 320, 200)),
    ).getbbox() is None
