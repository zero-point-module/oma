import hashlib
import json
import subprocess
import sys
from pathlib import Path

from PIL import Image

OMAY = Path(__file__).resolve().parents[1]
REPO = OMAY.parent
TOOL = OMAY / "tools" / "prepare_sprites.py"
VERIFY = OMAY / "tools" / "verify_assets.py"
PROFILES = ("oma_bunny", "oma_carpincho", "oma_dwarf", "oma_sapo")
SIZES = (128, 64, 32, 16)


def prepare_command(output: Path) -> list[str]:
    return [
        sys.executable,
        str(TOOL),
        "--repo-root",
        str(REPO),
        "--output",
        str(output),
    ]


def run_prepare(output: Path) -> None:
    subprocess.run(
        prepare_command(output),
        check=True,
        text=True,
        capture_output=True,
    )


def tree_hashes(root: Path) -> dict[str, str]:
    return {
        str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in sorted(root.rglob("*"))
        if path.is_file()
    }


def test_generates_deterministic_minimal_i8_asset_set(tmp_path: Path) -> None:
    first, second = tmp_path / "first", tmp_path / "second"
    run_prepare(first)
    run_prepare(second)
    assert tree_hashes(first) == tree_hashes(second)

    manifest = json.loads((first / "manifest.json").read_text())
    assert manifest["pillow_version"] == "11.3.0"
    assert manifest["format"] == "LV_COLOR_FORMAT_I8"
    assert manifest["image_total_bytes"] <= 524_288
    assert manifest["deferred_poses"] == [
        f"{profile}/{pose}.png"
        for profile in PROFILES
        for pose in ("idle2", "talk")
    ]
    assert len(manifest["assets"]) == 16
    assert manifest["header_file"] == "generated/oma_assets.h"
    header = (first / manifest["header_file"]).read_text()

    for asset in manifest["assets"]:
        assert asset["dimensions"] == [asset["size"], asset["size"]]
        assert asset["generated_bytes"] == 1024 + asset["size"] ** 2
        assert asset["format"] == "LV_COLOR_FORMAT_I8"
        assert len(asset["source_sha256"]) == 64
        assert len(asset["generated_sha256"]) == 64
        c_text = (first / asset["c_file"]).read_text()
        assert f"const lv_image_dsc_t {asset['symbol']}" in c_text
        assert f"extern const lv_image_dsc_t {asset['symbol']};" in header
        assert ".cf = LV_COLOR_FORMAT_I8" in c_text


def test_review_montage_and_verifier(tmp_path: Path) -> None:
    output = tmp_path / "assets"
    provenance = output / "licenses" / "PROVENANCE.md"
    provenance.parent.mkdir(parents=True)
    provenance.write_text("keep me\n")
    run_prepare(output)
    assert provenance.read_text() == "keep me\n"
    montage = Image.open(output / "review" / "sprite-montage.png")
    assert montage.mode == "RGBA"
    assert montage.width >= 4 * 128
    assert montage.height >= 128
    background = montage.getpixel((0, 0))
    for tile in range(4):
        x = tile * 160 + 20
        assert montage.getpixel((x, 40)) == background
        assert montage.getpixel((x + 119, 139)) == background
    result = subprocess.run(
        [sys.executable, str(VERIFY), "--repo-root", str(REPO), "--assets", str(output)],
        check=True,
        text=True,
        capture_output=True,
    )
    report = json.loads(result.stdout)
    assert report["pass"] is True
    assert report["asset_count"] == 16
    assert report["image_total_bytes"] <= report["image_ceiling_bytes"] == 524_288
    assert report["font_total_bytes"] == 59_240
    assert report["combined_total_bytes"] == 162_664
    assert report["combined_ceiling_bytes"] == 1_048_576


def test_prepare_refuses_to_delete_unmarked_output_tree(tmp_path: Path) -> None:
    output = tmp_path / "unrelated"
    sentinel = output / "generated" / "keep.txt"
    sentinel.parent.mkdir(parents=True)
    sentinel.write_text("do not delete\n")
    result = subprocess.run(
        prepare_command(output), text=True, capture_output=True
    )
    assert result.returncode != 0
    assert sentinel.read_text() == "do not delete\n"


def test_verifier_rejects_traversal_and_corrupted_integrity_fields(
    tmp_path: Path,
) -> None:
    output = tmp_path / "assets"
    run_prepare(output)
    manifest_path = output / "manifest.json"
    original = json.loads(manifest_path.read_text())

    mutations = (
        lambda data: data["assets"][0].__setitem__("source", "../outside.png"),
        lambda data: data["assets"][0].__setitem__("c_file", "/tmp/outside.c"),
        lambda data: data["assets"][0].__setitem__("data_sha256", "0" * 64),
        lambda data: data["assets"][0].__setitem__("dimensions", [1, 1]),
        lambda data: data["assets"][0].__setitem__("format", "WRONG"),
        lambda data: data.__setitem__("pillow_version", "0.0.0"),
        lambda data: data.__setitem__("image_ceiling_bytes", 999_999),
        lambda data: data["assets"][1].__setitem__(
            "symbol", data["assets"][0]["symbol"]
        ),
    )
    for mutate in mutations:
        changed = json.loads(json.dumps(original))
        mutate(changed)
        manifest_path.write_text(json.dumps(changed))
        result = subprocess.run(
            [
                sys.executable,
                str(VERIFY),
                "--repo-root",
                str(REPO),
                "--assets",
                str(output),
            ],
            text=True,
            capture_output=True,
        )
        assert result.returncode != 0, result.stdout + result.stderr
