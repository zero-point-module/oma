#!/usr/bin/env python3
"""Run all canonical Omay scenes and aggregate machine-readable UI metrics."""

from __future__ import annotations

import argparse
import json
import os
import subprocess
from pathlib import Path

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
REQUIRED = (
    "object_baseline",
    "object_max",
    "object_delta",
    "heap_baseline_bytes",
    "heap_end_bytes",
    "handler_p95_us",
    "max_continuous_invalidated_pixels",
    "continuous_full_screen_invalidations",
    "input_response_max_us",
    "failures",
)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--frames", type=int, default=120)
    parser.add_argument("--scene-timeout-seconds", type=float, default=30.0)
    args = parser.parse_args()
    if args.frames < 1:
        raise SystemExit("frames must be positive")
    if args.scene_timeout_seconds <= 0:
        raise SystemExit("scene timeout must be positive")

    binary = args.binary.resolve()
    args.report.parent.mkdir(parents=True, exist_ok=True)
    scene_dir = args.report.parent / "metric-scenes"
    scene_dir.mkdir(parents=True, exist_ok=True)
    environment = os.environ.copy()
    environment.setdefault("SDL_VIDEODRIVER", "dummy")
    scene_reports: dict[str, dict] = {}
    errors: list[str] = []

    if not binary.is_file():
        errors.append(f"simulator binary missing: {binary}")
    else:
        for scene in SCENES:
            path = scene_dir / f"{scene}.json"
            if path.exists():
                path.unlink()
            try:
                result = subprocess.run(
                    [
                        str(binary),
                        "--scene",
                        scene,
                        "--exercise",
                        "--frames",
                        str(args.frames),
                        "--metrics",
                        str(path),
                    ],
                    env=environment,
                    text=True,
                    capture_output=True,
                    timeout=args.scene_timeout_seconds,
                )
            except subprocess.TimeoutExpired:
                errors.append(f"scene timed out: {scene}")
                break
            except OSError as exc:
                errors.append(f"scene launch failed: {scene}: {exc}")
                break
            if result.returncode != 0:
                errors.append(
                    f"scene failed: {scene}: {result.stdout}{result.stderr}"
                )
                break
            try:
                data = json.loads(path.read_text())
            except (OSError, json.JSONDecodeError) as exc:
                errors.append(f"scene metrics invalid: {scene}: {exc}")
                break
            if not isinstance(data, dict):
                errors.append(f"scene metrics root invalid: {scene}")
                break
            missing = [field for field in REQUIRED if field not in data]
            if missing:
                errors.append(
                    f"scene metrics missing fields: {scene}: {', '.join(missing)}"
                )
                break
            scene_reports[scene] = data

    maxima = {}
    checks = {}
    if not errors and len(scene_reports) == len(SCENES):
        maxima = {
            "objects": max(value["object_max"] for value in scene_reports.values()),
            "object_delta": max(
                value["object_delta"] for value in scene_reports.values()
            ),
            "object_growth": max(
                value["object_max"] - value["object_baseline"]
                for value in scene_reports.values()
            ),
            "heap_end_delta_bytes": max(
                value["heap_end_bytes"] - value["heap_baseline_bytes"]
                for value in scene_reports.values()
            ),
            "handler_p95_us": max(
                value["handler_p95_us"] for value in scene_reports.values()
            ),
            "continuous_invalidated_pixels": max(
                value["max_continuous_invalidated_pixels"]
                for value in scene_reports.values()
            ),
            "continuous_full_screen_invalidations": max(
                value["continuous_full_screen_invalidations"]
                for value in scene_reports.values()
            ),
            "input_response_us": max(
                value["input_response_max_us"]
                for value in scene_reports.values()
            ),
            "failures": sum(
                value["failures"] for value in scene_reports.values()
            ),
        }
        checks = {
            "object_count": maxima["objects"] <= 160,
            "object_end_growth": maxima["object_delta"] == 0,
            "object_transient_growth": maxima["object_growth"] == 0,
            "heap_end_delta": maxima["heap_end_delta_bytes"] <= 1024,
            "handler_p95": maxima["handler_p95_us"] <= 16000,
            "continuous_invalidation":
                maxima["continuous_invalidated_pixels"] <= 7680,
            "no_continuous_full_screen":
                maxima["continuous_full_screen_invalidations"] == 0,
            "input_response": maxima["input_response_us"] <= 100000,
            "failures": maxima["failures"] == 0,
        }

    report = {
        "schema_version": 1,
        "display": [320, 240],
        "scene_count": len(scene_reports),
        "frames_per_scene": args.frames,
        "ceilings": {
            "objects": 160,
            "heap_end_delta_bytes": 1024,
            "handler_p95_us": 16000,
            "continuous_invalidated_pixels": 7680,
            "input_response_us": 100000,
        },
        "maxima": maxima,
        "checks": checks,
        "errors": errors,
        "pass": not errors and len(scene_reports) == len(SCENES)
        and all(checks.values()),
        "scenes": scene_reports,
    }
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({
        "scene_count": report["scene_count"],
        "maxima": maxima,
        "errors": errors,
        "pass": report["pass"],
    }, indent=2))
    return 0 if report["pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
