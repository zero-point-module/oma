# Oma A Factory Baseline Notes

- Physical device name: Oma A
- Factory network name: `badge-BFC8`
- Factory configuration name: `badge-0000`
- USB switch mode: UART
- Serial speed: 115200 baud
- Factory firmware: Solana OS 0.1.0
- Capture status: Incomplete

## Current Result

The badge boots and detects the LCD, flash, PSRAM, filesystem, and button expander during initial startup.

The baseline does not pass yet. The I2C scan reports SCL low and finds no devices. The required devices at `0x20` and `0x48` do not respond. The button expander stops responding after startup.

Two attempts to send the factory `r` command did not return a status report. The second attempt returned only the normal Solana OS 120-second status line. The single-key factory commands belong to the separate testkit firmware and are not confirmed for Solana OS 0.1.0.

A cold power cycle produced the same I2C failure. Solana OS made five recovery attempts and then stopped. It suggests opening Settings > Device info to retry. This result shows that the failure is repeatable, but it does not yet prove whether the cause is hardware or Solana OS.

All six buttons were pressed after the failure. The launcher did not move and the screen did not respond. Settings > Device info cannot be opened through the buttons in this state.

The user later reported a problem with the RST1 button and changed to Oma B. Oma A work is paused. Inspect the RST1 button before another physical reset attempt.

## Required Next Captures

1. Save a complete flash backup before firmware replacement.
2. Record the Solana OS hardware checks that are available through its user interface.
3. Save the full device-specific flash backup and its SHA-256 hash.
4. Record the microphone, RGB, battery, and SE050 tests through Solana OS, if another input path is available.
5. Use the separate testkit image only after the device-specific backup is complete.
