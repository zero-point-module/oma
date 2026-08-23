import json
import subprocess
from pathlib import Path
from typing import Optional

from PIL import Image

OMAY = Path(__file__).resolve().parents[1]
TOOL = OMAY / "tools" / "compare_screenshot.py"


def run_compare(
    actual: Path,
    golden: Path,
    report: Path,
    mask: Optional[Path] = None,
    tolerance: Optional[int] = None,
    max_different_fraction: Optional[float] = None,
):
    command = [
        "/usr/bin/python3",
        str(TOOL),
        "--actual",
        str(actual),
        "--golden",
        str(golden),
        "--report",
        str(report),
    ]
    if mask is not None:
        command.extend(["--mask", str(mask)])
    if tolerance is not None:
        command.extend(["--tolerance", str(tolerance)])
    if max_different_fraction is not None:
        command.extend(
            ["--max-different-fraction", str(max_different_fraction)]
        )
    return subprocess.run(command, text=True, capture_output=True)


def test_exact_comparison_and_explicit_mask(tmp_path: Path):
    golden = Image.new("RGB", (320, 240), (13, 7, 32))
    actual = golden.copy()
    golden_path = tmp_path / "golden.png"
    actual_path = tmp_path / "actual.png"
    report_path = tmp_path / "report.json"
    golden.save(golden_path)
    actual.save(actual_path)

    result = run_compare(actual_path, golden_path, report_path)
    assert result.returncode == 0, result.stdout + result.stderr
    assert json.loads(report_path.read_text())["pass"] is True

    actual.putpixel((10, 10), (255, 92, 122))
    actual.save(actual_path)
    result = run_compare(actual_path, golden_path, report_path)
    assert result.returncode != 0
    report = json.loads(report_path.read_text())
    assert report["different_pixels"] == 1
    assert report["pass"] is False

    mask = Image.new("L", (320, 240), 255)
    mask.putpixel((10, 10), 0)
    mask_path = tmp_path / "mask.png"
    mask.save(mask_path)
    result = run_compare(actual_path, golden_path, report_path, mask_path)
    assert result.returncode == 0, result.stdout + result.stderr
    assert json.loads(report_path.read_text())["pass"] is True


def test_rejects_invalid_thresholds_and_detects_alpha_only_difference(
    tmp_path: Path,
):
    golden = Image.new("RGBA", (320, 240), (13, 7, 32, 255))
    actual = golden.copy()
    golden_path = tmp_path / "golden.png"
    actual_path = tmp_path / "actual.png"
    report_path = tmp_path / "report.json"
    golden.save(golden_path)
    actual.save(actual_path)

    for tolerance in (-1, 256):
        result = run_compare(
            actual_path, golden_path, report_path, tolerance=tolerance
        )
        assert result.returncode != 0
    for fraction in (-0.01, 1.01):
        result = run_compare(
            actual_path,
            golden_path,
            report_path,
            max_different_fraction=fraction,
        )
        assert result.returncode != 0

    actual.putpixel((10, 10), (13, 7, 32, 0))
    actual.save(actual_path)
    result = run_compare(actual_path, golden_path, report_path)
    assert result.returncode != 0
    report = json.loads(report_path.read_text())
    assert report["different_pixels"] == 1
    assert report["max_channel_delta"] == 255
