import re
import time

import pytest


BOOT_READY_PATTERN = re.compile(
    r"OMA_BOOT_READY "
    r"protocol=(?P<protocol>\d+) "
    r"firmware=(?P<firmware>\d+\.\d+\.\d+) "
    r"target=(?P<target>[a-z0-9]+) "
    r"flash_bytes=(?P<flash_bytes>\d+) "
    r"psram_bytes=(?P<psram_bytes>\d+)"
)


def parse_boot_ready(text):
    match = BOOT_READY_PATTERN.search(text)
    if match is None:
        return None

    result = match.groupdict()
    result["protocol"] = int(result["protocol"])
    result["flash_bytes"] = int(result["flash_bytes"])
    result["psram_bytes"] = int(result["psram_bytes"])
    return result


def assert_expected_hardware(boot):
    assert boot["protocol"] == 1
    assert boot["firmware"] == "0.1.0"
    assert boot["target"] == "esp32s3"
    assert boot["flash_bytes"] == 16 * 1024 * 1024
    assert boot["psram_bytes"] >= 7 * 1024 * 1024


def test_parse_boot_ready():
    boot = parse_boot_ready(
        "I (123) oma: OMA_BOOT_READY protocol=1 firmware=0.1.0 "
        "target=esp32s3 flash_bytes=16777216 psram_bytes=8388608"
    )

    assert boot is not None
    assert_expected_hardware(boot)


def test_live_boot(request):
    port_name = request.config.getoption("--port")
    if port_name is None:
        pytest.skip("Use --port to run the live hardware boot test.")

    serial = pytest.importorskip("serial", reason="Install pyserial for live tests.")
    port = serial.Serial()
    port.port = port_name
    port.baudrate = 115200
    port.timeout = 0.1
    port.dtr = False
    port.rts = False

    received = ""
    deadline = time.monotonic() + 20

    try:
        port.open()
        while time.monotonic() < deadline:
            chunk = port.read(port.in_waiting or 1)
            if chunk:
                received += chunk.decode("utf-8", errors="replace")
                boot = parse_boot_ready(received)
                if boot is not None:
                    assert_expected_hardware(boot)
                    return
    finally:
        port.close()

    pytest.fail(f"OMA_BOOT_READY was not received on {port_name}. Output:\n{received}")
