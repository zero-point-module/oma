# Oma B Factory Baseline Result

Result: Pass

## Required Checks

| Check | Result | Evidence |
|---|---|---|
| ESP32-S3 boot | Pass | Factory testkit boot completed. |
| Flash | Pass | 16 MB detected; full backup verified. |
| PSRAM | Pass | 8 MB detected by esptool. |
| LCD | Pass | ILI9341 320x240 factory status passed. |
| I2C bus | Pass | SDA and SCL high; bus idle. |
| TCA9534 `0x20` | Pass | Address responded and all six buttons logged. |
| SE050 `0x48` | Pass | Address responded and returned a 35-byte ATR. |
| Buttons | Pass | PB1 through PB6 produced distinct press events. |
| Microphones | Pass | Both channels responded at approximately -41 dB and -39 dB. |
| RGB LEDs | Pass | Factory self-test completed; each button selected a distinct RGB value. |
| Battery input | Pass | Approximately 4.73 V measured while powered through USB. |
| USB HID | Pass | Factory status passed and Windows enumerated the HID interface. |

## Additional Finding

The GT911 responds at `0x14`, but its configuration resolution is zero and the factory firmware reports that the configuration looks invalid. Touch input is not required for the Oma version 1 baseline or user interface.

## Backup

- Size: 16,777,216 bytes
- SHA-256: `2dfa81298d2a045d132560237f109c02aa57dbfc2c057fdd2818f151239e90d5`
- Direct device verification: Passed
- Evidence directory: `flash-backup-20260822-214416/`
