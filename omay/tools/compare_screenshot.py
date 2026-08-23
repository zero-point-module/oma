#!/usr/bin/env python3
import argparse
import hashlib
import json
from pathlib import Path
from typing import List, Tuple, cast

from PIL import Image

DISPLAY_SIZE = (320, 240)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description="Compare raw Omay screenshots")
    parser.add_argument("--actual", type=Path, required=True)
    parser.add_argument("--golden", type=Path, required=True)
    parser.add_argument("--mask", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--tolerance", type=int, default=0)
    parser.add_argument("--max-different-fraction", type=float, default=0.0)
    args = parser.parse_args()
    if not 0 <= args.tolerance <= 255:
        raise SystemExit("tolerance must be between 0 and 255")
    if not 0.0 <= args.max_different_fraction <= 1.0:
        raise SystemExit("max different fraction must be between 0 and 1")

    actual = Image.open(args.actual).convert("RGBA")
    golden = Image.open(args.golden).convert("RGBA")
    if actual.size != DISPLAY_SIZE or golden.size != DISPLAY_SIZE:
        raise SystemExit("actual and golden must both be raw 320x240 images")
    mask = None
    if args.mask is not None:
        mask = Image.open(args.mask).convert("L")
        if mask.size != DISPLAY_SIZE:
            raise SystemExit("mask must be 320x240")

    different = 0
    compared = 0
    max_channel_delta = 0
    actual_pixels = cast(List[Tuple[int, int, int, int]], list(actual.getdata()))
    golden_pixels = cast(List[Tuple[int, int, int, int]], list(golden.getdata()))
    mask_pixels = list(mask.getdata()) if mask is not None else None
    for index, (actual_pixel, golden_pixel) in enumerate(
        zip(actual_pixels, golden_pixels)
    ):
        if mask_pixels is not None and mask_pixels[index] == 0:
            continue
        compared += 1
        delta = max(
            abs(actual_pixel[channel] - golden_pixel[channel])
            for channel in range(4)
        )
        max_channel_delta = max(max_channel_delta, delta)
        if delta > args.tolerance:
            different += 1

    fraction = different / compared if compared else 0.0
    passed = compared > 0 and fraction <= args.max_different_fraction
    report = {
        "schema_version": 1,
        "actual": str(args.actual),
        "actual_sha256": sha256(args.actual),
        "golden": str(args.golden),
        "golden_sha256": sha256(args.golden),
        "mask": str(args.mask) if args.mask is not None else None,
        "mask_sha256": sha256(args.mask) if args.mask is not None else None,
        "size": list(DISPLAY_SIZE),
        "tolerance": args.tolerance,
        "max_different_fraction": args.max_different_fraction,
        "compared_pixels": compared,
        "different_pixels": different,
        "different_fraction": fraction,
        "max_channel_delta": max_channel_delta,
        "pass": passed,
    }
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
