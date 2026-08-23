import json
import os
import subprocess
from pathlib import Path

OMAY = Path(__file__).resolve().parents[1]
SIM = OMAY / "simulator"
BINARY = SIM / "build" / "omay-sim"
RUNNER = OMAY / "tools" / "run_metrics.py"


def test_simulator_writes_bounded_machine_metrics(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    report_path = tmp_path / "metrics.json"
    environment = os.environ.copy()
    environment["SDL_VIDEODRIVER"] = "dummy"
    result = subprocess.run(
        [
            str(BINARY),
            "--scene",
            "home-disconnected",
            "--frames",
            "120",
            "--metrics",
            str(report_path),
        ],
        env=environment,
        text=True,
        capture_output=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    report = json.loads(report_path.read_text())
    assert report["handler_samples"] == 120
    assert 0 < report["object_count"] <= 160
    assert report["heap_peak_bytes"] >= report["heap_baseline_bytes"]
    assert report["heap_end_bytes"] <= report["heap_baseline_bytes"] + 1024
    assert report["handler_p95_us"] <= 16_000
    assert report["max_continuous_invalidated_pixels"] <= 7_680
    assert report["continuous_full_screen_invalidations"] == 0
    assert report["failures"] == 0


def test_exercised_scene_reports_bounded_dynamic_response(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    report_path = tmp_path / "dynamic-metrics.json"
    environment = os.environ.copy()
    environment["SDL_VIDEODRIVER"] = "dummy"
    result = subprocess.run(
        [
            str(BINARY),
            "--scene",
            "incoming-greet",
            "--exercise",
            "--frames",
            "120",
            "--metrics",
            str(report_path),
        ],
        env=environment,
        text=True,
        capture_output=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    report = json.loads(report_path.read_text())
    assert 0 < report["max_continuous_invalidated_pixels"] <= 7_680
    assert report["input_response_samples"] > 0
    assert report["input_response_max_us"] <= 100_000
    assert report["continuous_full_screen_invalidations"] == 0
    assert report["failures"] == 0


def test_metrics_runner_aggregates_all_ten_scenes(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    report_path = tmp_path / "ui-metrics.json"
    result = subprocess.run(
        [
            "/usr/bin/python3",
            str(RUNNER),
            "--binary",
            str(BINARY),
            "--report",
            str(report_path),
            "--frames",
            "120",
        ],
        text=True,
        capture_output=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    report = json.loads(report_path.read_text())
    assert report["scene_count"] == 10
    assert len(report["scenes"]) == 10
    assert all(report["checks"].values())
    assert report["pass"] is True
