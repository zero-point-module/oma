#!/usr/bin/env python3
import argparse
import json
import os
import subprocess
import time
from pathlib import Path
from typing import Optional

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
DYNAMIC_SCENES = {
    "home-disconnected",
    "home-connected",
    "peer-select",
    "outgoing-pending",
    "incoming-greet",
}
REQUIRED_METRIC_FIELDS = (
    "object_delta",
    "object_baseline",
    "object_max",
    "heap_baseline_bytes",
    "heap_end_bytes",
    "failures",
    "max_continuous_invalidated_pixels",
    "continuous_full_screen_invalidations",
    "handler_p95_us",
    "input_response_max_us",
)


def matching_frames(frame_count: int, modulo: int, remainder: int) -> int:
    return sum(
        1
        for frame in range(frame_count)
        if frame >= 5 and frame % modulo == remainder
    )


def scene_checks(report: dict, intent_count: int, expected_intents: int) -> dict:
    return {
        "object_end_growth": report["object_delta"] == 0,
        "object_transient_growth":
            report["object_max"] - report["object_baseline"] == 0,
        "object_ceiling": report["object_max"] <= 160,
        "heap_growth":
            report["heap_end_bytes"] - report["heap_baseline_bytes"] <= 1024,
        "missed_intents": intent_count == expected_intents,
        "assertions": report["failures"] == 0,
        "continuous_invalidation":
            report["max_continuous_invalidated_pixels"] <= 7680,
        "full_screen_during_continuous":
            report["continuous_full_screen_invalidations"] == 0,
        "handler_p95": report["handler_p95_us"] <= 16000,
        "input_response": report["input_response_max_us"] <= 100000,
    }


def metrics_error(metrics_path: Path) -> tuple[Optional[dict], Optional[str]]:
    if not metrics_path.is_file():
        return None, "metrics file missing"
    try:
        report = json.loads(metrics_path.read_text())
    except (OSError, json.JSONDecodeError) as exc:
        return None, f"metrics JSON invalid: {exc}"
    if not isinstance(report, dict):
        return None, "metrics root must be an object"
    missing = [field for field in REQUIRED_METRIC_FIELDS if field not in report]
    if missing:
        return None, f"metrics fields missing: {', '.join(missing)}"
    invalid = [
        field
        for field in REQUIRED_METRIC_FIELDS
        if isinstance(report[field], bool) or not isinstance(report[field], (int, float))
    ]
    if invalid:
        return None, f"metrics fields are not numeric: {', '.join(invalid)}"
    return report, None


def write_failure(
    report_path: Path,
    requested_duration: int,
    started: float,
    frames: int,
    scene: str,
    scene_reports: dict,
    checks: dict,
    error: str,
    process_output: str = "",
) -> int:
    partial = {
        "schema_version": 1,
        "requested_duration_seconds": requested_duration,
        "duration_seconds": time.monotonic() - started,
        "frames_per_scene": frames,
        "failed_scene": scene,
        "completed_scene_count": len(scene_reports),
        "checks": checks,
        "error": error,
        "pass": False,
        "scenes": scene_reports,
    }
    if process_output:
        partial["process_output"] = process_output
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(partial, indent=2) + "\n")
    print(json.dumps(partial, indent=2))
    return 1


def timeout_text(value: object) -> str:
    if value is None:
        return ""
    if isinstance(value, bytes):
        return value.decode("utf-8", errors="replace")
    return str(value)


def main() -> int:
    parser = argparse.ArgumentParser(description="Run the Omay SDL soak gate")
    parser.add_argument("--duration-seconds", type=int, default=1800)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--binary", type=Path)
    parser.add_argument("--scene-timeout-seconds", type=float)
    args = parser.parse_args()
    if args.duration_seconds < 1:
        raise SystemExit("duration must be at least one second")
    if args.scene_timeout_seconds is not None and args.scene_timeout_seconds <= 0:
        raise SystemExit("scene timeout must be positive")

    omay = Path(__file__).resolve().parents[1]
    binary = (
        args.binary.resolve()
        if args.binary is not None
        else omay / "simulator" / "build" / "omay-sim"
    )
    scene_timeout = (
        args.scene_timeout_seconds
        if args.scene_timeout_seconds is not None
        else max(30.0, args.duration_seconds / len(SCENES) * 1.6)
    )
    args.report.parent.mkdir(parents=True, exist_ok=True)
    scene_dir = args.report.parent / "soak-scenes"
    scene_dir.mkdir(parents=True, exist_ok=True)
    frames = max(120, int(args.duration_seconds / len(SCENES) / 0.005))
    environment = os.environ.copy()
    environment.setdefault("SDL_VIDEODRIVER", "dummy")
    started = time.monotonic()
    scene_reports = {}
    intent_count = 0

    if not binary.is_file():
        return write_failure(
            args.report,
            args.duration_seconds,
            started,
            frames,
            SCENES[0],
            scene_reports,
            {"binary_present": False},
            f"simulator binary missing: {binary}",
        )

    for scene in SCENES:
        metrics_path = scene_dir / f"{scene}.json"
        if metrics_path.exists():
            metrics_path.unlink()
        try:
            result = subprocess.run(
                [
                    str(binary),
                    "--scene",
                    scene,
                    "--exercise",
                    "--frames",
                    str(frames),
                    "--metrics",
                    str(metrics_path),
                ],
                env=environment,
                text=True,
                capture_output=True,
                timeout=scene_timeout,
            )
        except subprocess.TimeoutExpired as exc:
            return write_failure(
                args.report,
                args.duration_seconds,
                started,
                frames,
                scene,
                scene_reports,
                {"process_timeout": False},
                f"scene exceeded {scene_timeout:.3f} second timeout",
                timeout_text(exc.stdout) + timeout_text(exc.stderr),
            )
        except OSError as exc:
            return write_failure(
                args.report,
                args.duration_seconds,
                started,
                frames,
                scene,
                scene_reports,
                {"process_launch": False},
                f"simulator launch failed: {exc}",
            )

        scene_intents = result.stdout.count('"event":"intent"')
        if result.returncode != 0:
            return write_failure(
                args.report,
                args.duration_seconds,
                started,
                frames,
                scene,
                scene_reports,
                {"process_exit": False},
                f"simulator exited with {result.returncode}",
                result.stdout + result.stderr,
            )

        scene_report, invalid_metrics = metrics_error(metrics_path)
        if scene_report is None:
            return write_failure(
                args.report,
                args.duration_seconds,
                started,
                frames,
                scene,
                scene_reports,
                {"metrics_valid": False},
                invalid_metrics or "metrics invalid",
                result.stdout + result.stderr,
            )

        intent_count += scene_intents
        expected_scene_intents = (
            matching_frames(frames, 40, 10)
            if scene == "incoming-greet" else 0
        )
        checks = scene_checks(
            scene_report, scene_intents, expected_scene_intents
        )
        scene_report["soak_checks"] = checks
        scene_reports[scene] = scene_report
        if not all(checks.values()):
            return write_failure(
                args.report,
                args.duration_seconds,
                started,
                frames,
                scene,
                scene_reports,
                checks,
                "scene soak gate failed",
            )

    duration = time.monotonic() - started
    updates_each = matching_frames(frames, 20, 0)
    model_updates = updates_each * len(DYNAMIC_SCENES)
    expected_intents = matching_frames(frames, 40, 10)
    missed_intents = abs(expected_intents - intent_count)
    object_delta = max(report["object_delta"] for report in scene_reports.values())
    object_growth = max(
        report["object_max"] - report["object_baseline"]
        for report in scene_reports.values()
    )
    object_max = max(report["object_max"] for report in scene_reports.values())
    heap_end_delta = max(
        report["heap_end_bytes"] - report["heap_baseline_bytes"]
        for report in scene_reports.values()
    )
    failures = sum(report["failures"] for report in scene_reports.values())
    checks = {
        "duration": duration >= args.duration_seconds,
        "object_end_growth": object_delta == 0,
        "object_transient_growth": object_growth == 0,
        "object_ceiling": object_max <= 160,
        "heap_growth": heap_end_delta <= 1024,
        "missed_intents": missed_intents == 0,
        "assertions": failures == 0,
        "continuous_invalidation": max(
            report["max_continuous_invalidated_pixels"]
            for report in scene_reports.values()
        ) <= 7680,
        "full_screen_during_continuous": max(
            report["continuous_full_screen_invalidations"]
            for report in scene_reports.values()
        ) == 0,
        "handler_p95": max(
            report["handler_p95_us"] for report in scene_reports.values()
        ) <= 16000,
        "input_response": max(
            report["input_response_max_us"] for report in scene_reports.values()
        ) <= 100000,
    }
    report = {
        "schema_version": 1,
        "requested_duration_seconds": args.duration_seconds,
        "duration_seconds": duration,
        "scene_timeout_seconds": scene_timeout,
        "frames_per_scene": frames,
        "model_update_count": model_updates,
        "intent_count": intent_count,
        "expected_intent_count": expected_intents,
        "missed_intents": missed_intents,
        "object_delta": object_delta,
        "object_growth": object_growth,
        "object_max": object_max,
        "heap_end_delta_bytes": heap_end_delta,
        "assertions": failures,
        "checks": checks,
        "pass": all(checks.values()),
        "scenes": scene_reports,
    }
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({key: report[key] for key in (
        "duration_seconds",
        "model_update_count",
        "intent_count",
        "missed_intents",
        "object_delta",
        "object_growth",
        "object_max",
        "heap_end_delta_bytes",
        "pass",
    )}, indent=2))
    return 0 if report["pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
