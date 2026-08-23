#!/usr/bin/env python3
"""Verify generated Omay assets without rewriting them."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path
from typing import Optional

from PIL import Image

CEILING = 524_288
FONT_CEILING = 65_536
COMBINED_CEILING = 1_048_576
FONT_ENTRIES = (
    ("lv_font_montserrat_10", 9_445),
    ("lv_font_montserrat_12", 11_565),
    ("lv_font_montserrat_14", 13_725),
    ("lv_font_montserrat_16", 15_985),
    ("oma_ui_font_custom_glyphs", 300),
)
FONT_TOTAL = sum(size for _, size in FONT_ENTRIES)
PILLOW_VERSION = "11.3.0"
FORMAT = "LV_COLOR_FORMAT_I8"
COMMAND = "python3 omay/tools/prepare_sprites.py --repo-root . --output omay/assets"
OUTPUT_MARKER = ".omay-assets-output"
OUTPUT_MARKER_TEXT = "omay deterministic asset output v1\n"
PROFILES = ("oma_bunny", "oma_carpincho", "oma_dwarf", "oma_sapo")
SIZES = (128, 64, 32, 16)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def safe_path(root: Path, value: object, label: str, errors: list[str]) -> Optional[Path]:
    if not isinstance(value, str) or not value:
        errors.append(f"invalid {label} path")
        return None
    relative = Path(value)
    if relative.is_absolute() or ".." in relative.parts:
        errors.append(f"unsafe {label} path: {value}")
        return None
    root = root.resolve()
    candidate = (root / relative).resolve()
    try:
        candidate.relative_to(root)
    except ValueError:
        errors.append(f"unsafe {label} path: {value}")
        return None
    return candidate


def parse_i8_bytes(text: str, symbol: str) -> Optional[bytes]:
    match = re.search(
        rf"uint8_t\s+{re.escape(symbol)}_map\[\]\s*=\s*\{{(.*?)\}};",
        text,
        re.DOTALL,
    )
    if match is None:
        return None
    values = re.findall(r"0x([0-9a-fA-F]{2})", match.group(1))
    return bytes(int(value, 16) for value in values)


def verify(repo: Path, assets_dir: Path) -> dict:
    repo = repo.resolve()
    assets_dir = assets_dir.resolve()
    errors: list[str] = []
    manifest_path = assets_dir / "manifest.json"
    try:
        manifest = json.loads(manifest_path.read_text())
    except (OSError, json.JSONDecodeError) as exc:
        return {
            "pass": False,
            "errors": [f"manifest invalid: {exc}"],
            "asset_count": 0,
            "image_total_bytes": 0,
            "image_ceiling_bytes": CEILING,
        }

    expected_top = {
        "schema_version": 1,
        "pillow_version": PILLOW_VERSION,
        "command": COMMAND,
        "format": FORMAT,
        "image_ceiling_bytes": CEILING,
        "output_marker": OUTPUT_MARKER,
    }
    for field, expected in expected_top.items():
        if manifest.get(field) != expected:
            errors.append(f"invalid manifest {field}")

    marker = assets_dir / OUTPUT_MARKER
    if not marker.is_file() or marker.read_text() != OUTPUT_MARKER_TEXT:
        errors.append("managed asset output marker missing or invalid")

    raw_assets = manifest.get("assets")
    assets = raw_assets if isinstance(raw_assets, list) else []
    if not isinstance(raw_assets, list):
        errors.append("manifest assets must be a list")

    expected_pairs = {
        (profile, size) for profile in PROFILES for size in SIZES
    }
    actual_pairs = {
        (item.get("profile"), item.get("size"))
        for item in assets
        if isinstance(item, dict)
    }
    if actual_pairs != expected_pairs or len(assets) != 16:
        errors.append("asset set is not the required 4 profiles x 4 sizes")

    symbols = [item.get("symbol") for item in assets if isinstance(item, dict)]
    c_files = [item.get("c_file") for item in assets if isinstance(item, dict)]
    if len(symbols) != len(set(symbols)):
        errors.append("asset symbols are not unique")
    if len(c_files) != len(set(c_files)):
        errors.append("asset C files are not unique")

    header = safe_path(
        assets_dir, manifest.get("header_file"), "header_file", errors
    )
    header_text = header.read_text() if header is not None and header.is_file() else ""
    if not header_text:
        errors.append("generated asset header missing")

    total = 0
    for index, raw_item in enumerate(assets):
        if not isinstance(raw_item, dict):
            errors.append(f"asset {index} is not an object")
            continue
        item = raw_item
        profile = item.get("profile")
        size = item.get("size")
        symbol = item.get("symbol")
        if profile not in PROFILES or size not in SIZES or not isinstance(symbol, str):
            errors.append(f"invalid asset identity at index {index}")
            continue
        expected_symbol = f"oma_sprite_{profile.removeprefix('oma_')}_idle1_{size}"
        expected_source = f"sprites/{profile}/idle1.png"
        expected_c_file = f"generated/{expected_symbol}.c"
        expected_bytes = 1024 + size * size
        expected_fields = {
            "pose": "idle1",
            "dimensions": [size, size],
            "symbol": expected_symbol,
            "format": FORMAT,
            "source": expected_source,
            "command": COMMAND,
            "pillow_version": PILLOW_VERSION,
            "generated_bytes": expected_bytes,
            "c_file": expected_c_file,
        }
        for field, expected in expected_fields.items():
            if item.get(field) != expected:
                errors.append(f"invalid {field}: {expected_symbol}")

        source = safe_path(repo, item.get("source"), "source", errors)
        generated = safe_path(
            assets_dir, item.get("c_file"), "c_file", errors
        )
        source_hash = item.get("source_sha256")
        generated_hash = item.get("generated_sha256")
        data_hash = item.get("data_sha256")
        if (
            source is None
            or not source.is_file()
            or not isinstance(source_hash, str)
            or sha256(source.read_bytes()) != source_hash
        ):
            errors.append(f"source hash mismatch: {expected_source}")

        generated_text = ""
        if generated is None or not generated.is_file():
            errors.append(f"generated file missing: {expected_c_file}")
        else:
            generated_bytes = generated.read_bytes()
            if not isinstance(generated_hash, str) or sha256(generated_bytes) != generated_hash:
                errors.append(f"generated hash mismatch: {expected_c_file}")
            try:
                generated_text = generated_bytes.decode("utf-8")
            except UnicodeDecodeError:
                errors.append(f"generated C is not UTF-8: {expected_c_file}")

        encoded = parse_i8_bytes(generated_text, expected_symbol)
        if encoded is None:
            errors.append(f"generated I8 array missing: {expected_symbol}")
        else:
            if len(encoded) != expected_bytes:
                errors.append(f"generated I8 byte count mismatch: {expected_symbol}")
            if not isinstance(data_hash, str) or sha256(encoded) != data_hash:
                errors.append(f"generated data hash mismatch: {expected_symbol}")

        descriptor_fragments = (
            ".cf = LV_COLOR_FORMAT_I8",
            f".w = {size}",
            f".h = {size}",
            f".stride = {size}",
            f"const lv_image_dsc_t {expected_symbol}",
        )
        if any(fragment not in generated_text for fragment in descriptor_fragments):
            errors.append(f"generated descriptor mismatch: {expected_symbol}")
        declaration = f"extern const lv_image_dsc_t {expected_symbol};"
        if header_text.count(declaration) != 1:
            errors.append(f"missing or duplicate declaration: {expected_symbol}")
        total += expected_bytes

    if manifest.get("image_total_bytes") != total:
        errors.append("manifest image total mismatch")
    if total > CEILING:
        errors.append("image allocation exceeded")

    montage = safe_path(
        assets_dir, manifest.get("review_montage"), "review_montage", errors
    )
    if montage is None or not montage.is_file():
        errors.append("review montage missing")
    else:
        try:
            with Image.open(montage) as image:
                if image.mode != "RGBA" or image.size != (640, 176):
                    errors.append("review montage mode or dimensions invalid")
        except OSError as exc:
            errors.append(f"review montage invalid: {exc}")

    if FONT_TOTAL > FONT_CEILING:
        errors.append("font allocation exceeded")
    combined = total + FONT_TOTAL
    if combined > COMBINED_CEILING:
        errors.append("combined static allocation exceeded")
    return {
        "pass": not errors,
        "errors": errors,
        "asset_count": len(assets),
        "image_total_bytes": total,
        "image_ceiling_bytes": CEILING,
        "font_entries": [
            {"name": name, "bytes": size} for name, size in FONT_ENTRIES
        ],
        "font_total_bytes": FONT_TOTAL,
        "font_ceiling_bytes": FONT_CEILING,
        "font_measurement": "Apple Clang linked-section baseline",
        "combined_total_bytes": combined,
        "combined_ceiling_bytes": COMBINED_CEILING,
        "combined_headroom_bytes": COMBINED_CEILING - combined,
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    report = verify(args.repo_root.resolve(), args.assets.resolve())
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.report is not None:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(rendered)
    print(rendered, end="")
    raise SystemExit(0 if report["pass"] else 1)


if __name__ == "__main__":
    main()
