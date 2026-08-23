from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OMAY_DIR = Path(os.environ.get("OMAY_DIR", ROOT / "omay"))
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
    "oma_message_id": [
        "tests/host/test_oma_message_id.c",
        "firmware/main/oma_message_id.c",
    ],
    "oma_button_filter": [
        "tests/host/test_oma_button_filter.c",
        "firmware/components/oma_board/oma_button_filter.c",
    ],
    "oma_display_resources": [
        "tests/host/test_oma_display_resources.c",
        "firmware/components/oma_board/oma_display_resources.c",
    ],
    "oma_ui_key_map": [
        "tests/host/test_oma_ui_key_map.c",
        "firmware/components/oma_ui/oma_ui_key_map.c",
    ],
    "oma_peer_directory": [
        "tests/host/test_oma_peer_directory.c",
        "firmware/main/oma_peer_directory.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_session_tracker": [
        "tests/host/test_oma_session_tracker.c",
        "firmware/main/oma_session_tracker.c",
    ],
    "oma_gatt_poll_dispatch": [
        "tests/host/test_oma_gatt_poll_dispatch.c",
        "firmware/main/oma_gatt_poll_dispatch.c",
    ],
    "oma_ui_startup_gate": [
        "tests/host/test_oma_ui_startup_gate.c",
        "firmware/components/oma_ui/oma_ui_startup_gate.c",
    ],
    "oma_ui_model_adapter": [
        "tests/host/test_oma_ui_model_adapter.c",
        "firmware/main/oma_ui_model_adapter.c",
        "firmware/main/oma_peer_directory.c",
        "firmware/main/oma_core.c",
        "firmware/main/oma_protocol.c",
    ],
    "oma_command": [
        "tests/host/test_oma_command.c",
        "firmware/main/oma_command.c",
        "firmware/main/oma_state_store.c",
        "firmware/main/oma_core.c",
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
                "-Ifirmware/components/oma_board/include",
                "-Ifirmware/components/oma_ui/include",
                f"-I{OMAY_DIR / 'include'}",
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
