from pathlib import Path


EVIDENCE_ROOT = Path(__file__).parent / "evidence"


def test_oma_b_factory_baseline():
    log = (EVIDENCE_ROOT / "oma-b" / "factory-live-test.log").read_text(
        encoding="utf-8"
    )

    required_markers = [
        "LCD ILI9341 : PASS",
        "PDM mic     : PASS",
        "TCA9534 btns: PASS  @0x20",
        "SE050       : PASS  @0x48 ATR=35B",
        "WS2812B RGB : PASS",
        "USB HID     : PASS",
        "I2C bus     : idle/ok",
        "Battery: 4.729V",
        "Mic: found=1",
        "SE050 OK, ATR 35B",
        "RGB self-test done.",
    ]

    for marker in required_markers:
        assert marker in log

    for button in range(1, 7):
        assert f"PB{button} pressed" in log


def test_oma_a_failure_is_recorded():
    notes = (EVIDENCE_ROOT / "oma-a" / "capture-notes.md").read_text(
        encoding="utf-8"
    )

    assert "baseline does not pass" in notes
    assert "I2C scan reports SCL low" in notes
    assert "RST1 button" in notes
