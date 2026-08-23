import json
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Optional

OMAY = Path(__file__).resolve().parents[1]
SIM = OMAY / "simulator"
BINARY = SIM / "build" / "omay-sim"
GOLDENS = OMAY / "tests" / "golden"
TOOL = OMAY / "tools" / "verify_goldens.py"


def run_tool(
    golden_dir: Path, capture: bool = False, report: Optional[Path] = None
):
    command = [
        sys.executable,
        str(TOOL),
        "--golden-dir",
        str(golden_dir),
    ]
    if capture:
        command.extend(["--binary", str(BINARY)])
    if report is not None:
        command.extend(["--report", str(report)])
    return subprocess.run(command, text=True, capture_output=True)


def test_golden_manifest_and_real_captures_are_exact(tmp_path: Path):
    subprocess.run(["make", "-C", str(SIM), "all"], check=True, capture_output=True)
    report = tmp_path / "golden-check.json"
    result = run_tool(GOLDENS, capture=True, report=report)
    assert result.returncode == 0, result.stdout + result.stderr
    assert json.loads(report.read_text())["pass"] is True


def test_golden_manifest_rejects_missing_entries(tmp_path: Path):
    copied = tmp_path / "golden"
    shutil.copytree(GOLDENS, copied)
    manifest = copied / "MANIFEST.sha256"
    lines = manifest.read_text().splitlines()
    manifest.write_text("\n".join(lines[:-1]) + "\n")
    result = run_tool(copied)
    assert result.returncode != 0
