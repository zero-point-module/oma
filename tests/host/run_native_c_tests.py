from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ZIG_PYTHON = ROOT / ".tools" / "host-tests" / "Scripts" / "python.exe"
BIN_DIR = ROOT / ".tools" / "test-bin"

SUITES = {
    "oma_boot_gate": [
        "tests/host/test_oma_boot_gate.c",
        "firmware/main/oma_boot_gate.c",
    ],
    "oma_protocol": [
        "tests/host/test_oma_protocol.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_ble_fragment": [
        "tests/host/test_oma_ble_fragment.c",
        "firmware/main/oma_ble_fragment.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_ble_fragment_edges": [
        "tests/host/test_oma_ble_fragment_edges.c",
        "firmware/main/oma_ble_fragment.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_gatt_controller": [
        "tests/host/test_oma_gatt_controller.c",
        "firmware/main/oma_gatt_controller.c",
        "firmware/main/oma_ble_fragment.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_gatt_controller_edges": [
        "tests/host/test_oma_gatt_controller_edges.c",
        "firmware/main/oma_gatt_controller.c",
        "firmware/main/oma_ble_fragment.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_core": [
        "tests/host/test_oma_core.c",
        "firmware/main/oma_core.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_core_flow": [
        "tests/host/test_oma_core_flow.c",
        "firmware/main/oma_core.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_state_store": [
        "tests/host/test_oma_state_store.c",
        "firmware/main/oma_state_store.c",
        "firmware/main/oma_core.c",
        "firmware/main/oma_protocol.c",
    ],
}


def run(command: list[str]) -> None:
    subprocess.run(command, cwd=ROOT, check=True)


def main() -> int:
    if not ZIG_PYTHON.is_file():
        print(f"missing host tool: {ZIG_PYTHON}", file=sys.stderr)
        return 2

    BIN_DIR.mkdir(parents=True, exist_ok=True)
    for name, sources in SUITES.items():
        executable = BIN_DIR / f"test_{name}.exe"
        run(
            [
                str(ZIG_PYTHON),
                "-m",
                "ziglang",
                "cc",
                "-std=c11",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-Ifirmware/main",
                *sources,
                "-o",
                str(executable),
            ]
        )
        run([str(executable)])

    print(f"PASS {len(SUITES)} native C host suites")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
