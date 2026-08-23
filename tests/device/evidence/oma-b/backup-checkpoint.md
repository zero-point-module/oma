# Oma B Backup Checkpoint

Checkpoint time: 2026-08-22 22:16 America/Buenos_Aires

## Verified Identity

- Chip: ESP32-S3 QFN56 revision 0.2
- CPU: Dual core, 240 MHz
- Embedded PSRAM: 8 MB
- Crystal: 40 MHz
- Flash manufacturer: `c8`
- Flash device: `4018`
- Detected flash size: 16 MB
- Flash mode in eFuse: quad
- Flash voltage in eFuse: 3.3 V
- USB mode in ROM: USB-Serial/JTAG
- Device MAC: recorded in the local esptool logs

## Verified Security State

- Secure boot: Disabled
- Flash encryption: Disabled
- SPI boot crypt count: `0x0`
- Key blocks 0 through 5: USER/EMPTY as reported by esptool

## Connection Findings

- The CH340 UART switch position did not enumerate a Windows COM port.
- HID/native USB mode enumerated the factory HID device and CDC port COM7.
- Opening native CDC did not return testkit text for `r` or `s`.
- The device later enumerated as USB Serial/JTAG on COM8.
- The esptool RAM stub can read identity and security data but drops when flash reading starts.
- A ROM-only 65,536-byte flash read completed successfully.
- `esptool verify-flash` confirmed that the 65,536-byte probe matches device flash.

## Completed Operation

A ROM-only full 16 MB read started at 2026-08-22 21:44:19 on COM8 and completed successfully. It used `--no-stub` and performed no erase or write.

- Bytes saved: 16,777,216
- SHA-256: `2dfa81298d2a045d132560237f109c02aa57dbfc2c057fdd2818f151239e90d5`
- Device comparison: Passed
- Verification result: esptool digest matched the device flash
- Evidence directory: `flash-backup-20260822-214416/`

To create a new verified backup, rerun:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/backup-oma-flash.ps1 -Port COM8 -Device oma-b
```

Confirm that COM8 is still the active ESP32-S3 USB Serial/JTAG port before rerunning it. A new backup is not required for the current baseline.
