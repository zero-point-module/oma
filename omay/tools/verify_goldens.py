#!/usr/bin/env python3
"""Verify Omay golden hashes and optionally compare real simulator captures."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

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
DISPLAY_SIZE = (320, 240)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify_manifest(golden_dir: Path) -> list[str]:
    errors: list[str] = []
    expected = {f"{scene}.png" for scene in SCENES}
    manifest = golden_dir / "MANIFEST.sha256"
    if not manifest.is_file():
        return ["golden manifest missing"]
    declared: dict[str, str] = {}
    for line in manifest.read_text().splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  ([A-Za-z0-9-]+\.png)", line)
        if match is None:
            errors.append(f"invalid golden hash line: {line}")
            continue
        name = match.group(2)
        if name in declared:
            errors.append(f"duplicate golden path: {name}")
            continue
        declared[name] = match.group(1)
        path = golden_dir / name
        if not path.is_file() or sha256(path) != match.group(1):
            errors.append(f"golden hash mismatch: {name}")
    if set(declared) != expected:
        missing = sorted(expected - set(declared))
        extra = sorted(set(declared) - expected)
        if missing:
            errors.append(f"golden manifest missing: {', '.join(missing)}")
        if extra:
            errors.append(f"golden manifest unexpected: {', '.join(extra)}")
    pngs = {path.name for path in golden_dir.glob("*.png")}
    if pngs != expected:
        errors.append("golden directory PNG set does not match canonical scenes")
    for name in expected:
        path = golden_dir / name
        if not path.is_file():
            continue
        try:
            with Image.open(path) as image:
                if image.size != DISPLAY_SIZE:
                    errors.append(f"golden dimensions invalid: {name}")
        except OSError as exc:
            errors.append(f"golden image invalid: {name}: {exc}")
    return errors


def verify_captures(golden_dir: Path, binary: Path) -> list[str]:
    errors: list[str] = []
    if not binary.is_file():
        return [f"simulator binary missing: {binary}"]
    environment = os.environ.copy()
    environment.setdefault("SDL_VIDEODRIVER", "dummy")
    with tempfile.TemporaryDirectory(prefix="omay-golden-") as temporary:
        output_dir = Path(temporary)
        for scene in SCENES:
            actual = output_dir / f"{scene}.png"
            try:
                result = subprocess.run(
                    [
                        str(binary),
                        "--scene",
                        scene,
                        "--frames",
                        "30",
                        "--screenshot",
                        str(actual),
                    ],
                    env=environment,
                    text=True,
                    capture_output=True,
                    timeout=15,
                )
            except subprocess.TimeoutExpired:
                errors.append(f"simulator capture timed out: {scene}")
                continue
            if result.returncode != 0:
                errors.append(
                    f"simulator capture failed: {scene}: "
                    f"{result.stdout}{result.stderr}"
                )
                continue
            try:
                with Image.open(actual) as actual_image, Image.open(
                    golden_dir / f"{scene}.png"
                ) as golden_image:
                    actual_rgba = actual_image.convert("RGBA")
                    golden_rgba = golden_image.convert("RGBA")
                    if actual_rgba.size != DISPLAY_SIZE:
                        errors.append(f"capture dimensions invalid: {scene}")
                    elif ImageChops.difference(actual_rgba, golden_rgba).getbbox() is not None:
                        errors.append(f"capture differs from golden: {scene}")
            except OSError as exc:
                errors.append(f"capture unreadable: {scene}: {exc}")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--golden-dir", type=Path, required=True)
    parser.add_argument("--binary", type=Path)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    golden_dir = args.golden_dir.resolve()
    errors = verify_manifest(golden_dir)
    if not errors and args.binary is not None:
        errors.extend(verify_captures(golden_dir, args.binary.resolve()))
    report = {
        "schema_version": 1,
        "scene_count": len(SCENES),
        "captures_checked": args.binary is not None,
        "errors": errors,
        "pass": not errors,
    }
    rendered = json.dumps(report, indent=2) + "\n"
    if args.report is not None:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(rendered)
    print(rendered, end="")
    return 0 if report["pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
