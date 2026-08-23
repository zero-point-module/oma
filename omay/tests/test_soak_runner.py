import runpy
import json
import os
import subprocess
import sys
from pathlib import Path

OMAY = Path(__file__).resolve().parents[1]
SIM = OMAY / "simulator"
RUNNER = OMAY / "tools" / "run_soak.py"


def test_soak_runner_writes_machine_report(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    report = tmp_path / "soak.json"
    environment = os.environ.copy()
    environment["SDL_VIDEODRIVER"] = "dummy"
    result = subprocess.run(
        [
            "/usr/bin/python3",
            str(RUNNER),
            "--duration-seconds",
            "1",
            "--report",
            str(report),
        ],
        env=environment,
        text=True,
        capture_output=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    data = json.loads(report.read_text())
    assert data["duration_seconds"] >= 1
    assert data["object_delta"] == 0
    assert data["object_growth"] == 0
    assert data["missed_intents"] == 0
    assert len(data["scenes"]) == 10
    assert all(
        all(scene["soak_checks"].values())
        for scene in data["scenes"].values()
    )
    assert data["pass"] is True


def test_scene_checks_fail_closed_on_each_resource_regression():
    scene_checks = runpy.run_path(str(RUNNER))["scene_checks"]
    baseline = {
        "object_delta": 0,
        "object_baseline": 20,
        "object_max": 20,
        "heap_baseline_bytes": 1000,
        "heap_end_bytes": 1100,
        "failures": 0,
        "max_continuous_invalidated_pixels": 5000,
        "continuous_full_screen_invalidations": 0,
        "handler_p95_us": 1000,
        "input_response_max_us": 2000,
    }
    assert all(scene_checks(baseline, 2, 2).values())

    regressions = (
        ("object_delta", 1, "object_end_growth"),
        ("object_max", 21, "object_transient_growth"),
        ("object_max", 161, "object_ceiling"),
        ("continuous_full_screen_invalidations", 1,
         "full_screen_during_continuous"),
    )
    for field, value, failed_check in regressions:
        report = dict(baseline)
        report[field] = value
        assert scene_checks(report, 2, 2)[failed_check] is False


def run_fake_soak(binary: Path, report: Path, timeout: float = 2.0):
    return subprocess.run(
        [
            sys.executable,
            str(RUNNER),
            "--duration-seconds",
            "1",
            "--report",
            str(report),
            "--binary",
            str(binary),
            "--scene-timeout-seconds",
            str(timeout),
        ],
        text=True,
        capture_output=True,
    )


def write_fake_binary(path: Path, behavior: str) -> None:
    path.write_text(
        "#!/usr/bin/env python3\n"
        "import json,sys,time\n"
        "from pathlib import Path\n"
        "metrics=Path(sys.argv[sys.argv.index('--metrics')+1])\n"
        + behavior
    )
    path.chmod(0o755)


def test_soak_runner_times_out_and_writes_partial_report(tmp_path: Path):
    binary = tmp_path / "hang.py"
    write_fake_binary(binary, "time.sleep(2)\n")
    report = tmp_path / "timeout.json"
    result = run_fake_soak(binary, report, timeout=0.1)
    assert result.returncode != 0
    data = json.loads(report.read_text())
    assert data["pass"] is False
    assert data["failed_scene"] == "home-disconnected"
    assert data["checks"]["process_timeout"] is False


def test_soak_runner_reports_invalid_metrics_without_traceback(tmp_path: Path):
    behaviors = (
        "pass\n",
        "metrics.write_text('{')\n",
        "metrics.write_text(json.dumps({'object_delta': 0}))\n",
    )
    for index, behavior in enumerate(behaviors):
        binary = tmp_path / f"invalid-{index}.py"
        write_fake_binary(binary, behavior)
        report = tmp_path / f"invalid-{index}.json"
        result = run_fake_soak(binary, report)
        assert result.returncode != 0
        data = json.loads(report.read_text())
        assert data["pass"] is False
        assert data["failed_scene"] == "home-disconnected"
        assert data["checks"]["metrics_valid"] is False
