# Oma B Factory Baseline Notes

- Physical device name: Oma B
- Screen mode: Badge Test Mode
- Factory firmware: Factory testkit
- Capture status: Complete; factory baseline passed

## Current Result

The badge powers on and shows Badge Test Mode. This differs from Oma A, which boots Solana OS 0.1.0.

The CH340 UART position did not expose a COM port. In HID/native USB mode, Windows detects the ESP32-S3 USB composite device with VID `303A`, PID `1001`, and USB serial port `COM7`.

COM7 opens successfully. The first native USB probe sent `r` and `s`, but the testkit returned no serial text. Command input can be UART0-only or can require a different line format. Confirm this from the testkit source before more command attempts.

The exact testkit source confirms that commands are single bytes and that the logger can read from UART0 or USB CDC when USB logging is compiled in. The device later enumerated as USB Serial/JTAG on COM8. Identity, flash, and security reads passed there. See `backup-checkpoint.md`.

## Required Next Captures

The full 16 MB flash backup completed and passed direct device verification. Its SHA-256 is `2dfa81298d2a045d132560237f109c02aa57dbfc2c057fdd2818f151239e90d5`.

The CH340 UART later enumerated as COM6. The complete factory capture passed the LCD, microphones, TCA9534 buttons, SE050, battery, RGB, USB HID, and I2C checks. All six buttons produced distinct events. See `factory-live-test.log` and `factory-baseline-result.md`.

No additional factory baseline capture is required for Oma B.
