# OMA-B firmware handoff — 2026-08-23

## Immediate objective

Continue the physical OMA-B BLE investigation. The badge now boots, advertises, connects, exposes the frozen GATT service, returns the status prefix, and accepts fragments 1–4. Windows cancels the fifth and final write-with-response operation. No ACK notification arrives.

Do not access OMA-A. Before each flash, confirm that only OMA-B is connected and get explicit user authorization. Use an app-only flash unless the bootloader or partition table changes.

## Git state

Repository:

`C:\Users\marodriguez\Desktop\Martin\Proyectos\Dev\oma`

Branch: `main`

Local HEAD:

`761a96bed5a7427160d19f285b6b0d5903b748eb`

Recorded remote `origin/main`:

`d60ba30a5e0a447e11ec28949efb84bb867b672f`

Local `main` is nine commits ahead of `origin/main`.

The two latest commits are:

- `74eac8d` — `fix(firmware): authorize interaction results by direction`
- `761a96b` — `fix(firmware): harden BLE session handling`

The tracked working tree was clean after these commits. No test or verification command ran before the commits, as requested by the user. Commits used `--no-verify`.

### Push status

The commits are **not pushed**.

`git push origin main` failed with HTTP 403:

```text
remote: Permission to zero-point-module/oma.git denied to marneo23.
fatal: unable to access 'https://github.com/zero-point-module/oma/':
The requested URL returned error: 403
```

This was an authorization failure, not a merge conflict. There are no known Git conflicts.

Both HTTPS and SSH currently authenticate as `marneo23`. `gh auth status` reports an active `marneo23` account with `repo` scope, but that account has no write permission to `zero-point-module/oma`. A second configured account, `marodriguezquadion`, has an invalid keyring token. Obtain valid repository write access or switch to an authorized account before retrying the push.

### Untracked local material

Preserve these files and directories. Do not add them to the firmware commits without explicit review:

- `.hermes/`
- `MANIFEST.sha256`
- `RESUME-PROMPT.md` — this handoff
- `build-clean-20260823/`
- `build-f4/`
- `firmware/build/`
- `firmware/sdkconfig`
- `firmware/sdkconfig.clean-20260823`
- `firmware/sdkconfig.f4`
- `tests/device/__pycache__/`
- `tests/device/evidence/`
- `tests/device/test_factory_baseline.py`
- `tests/host/__pycache__/`

A permission warning can occur when Git scans `.pytest_cache/`.

## Target hardware

At the last physical confirmation, only OMA-B was connected.

- Port: `COM6`
- USB adapter: CH340, VID:PID `1A86:7523`
- Target: ESP32-S3 revision 0.2
- Flash: 16 MiB
- PSRAM: 8 MiB
- ESP32-S3 controller MAC reported by esptool: `48:ca:43:33:a4:04`
- BLE advertiser address observed by Windows: `48:CA:43:33:A4:06`

Do not assume COM6 still identifies OMA-B after a reconnect. Re-enumerate and ask the user to confirm physical isolation before another flash.

## Recovery backup

The verified OMA-B full-flash backup is 16,777,216 bytes. The live and archive copies match this SHA-256:

`2dfa81298d2a045d132560237f109c02aa57dbfc2c057fdd2818f151239e90d5`

Live copy:

`tests/device/evidence/oma-b/flash-backup-20260822-214416/oma-b-full-flash.bin`

Archive copy:

`C:\Users\marodriguez\Desktop\Martin\Proyectos\Dev\oma-archive\phase0-20260823\evidence\oma-b\flash-backup-20260822-214416\oma-b-full-flash.bin`

Do not delete or overwrite either backup.

## Implemented fixes now committed

The current HEAD contains these blocker fixes:

- Interaction-result source authorization follows the active interaction direction.
- Final-fragment admission is transactional when the inbound queue is full.
- Completed final fragments remain retryable under the intended queue-full behavior.
- Connection-local command and event work carries a connection generation.
- Stale application results are rejected after disconnect or reconnect.
- Failed notifications do not strand later queued frames.
- BLE controller access is serialized with one static FreeRTOS mutex.
- `xSemaphoreTake` and `xSemaphoreGive` execute outside `configASSERT`, so synchronization remains active when assertions are disabled.
- The controller lock is released before synchronous NimBLE notification calls.
- NVS initialization failure does not trigger destructive state erasure.
- Chained write mbufs are flattened into fixed bounded storage.
- The NimBLE notify-only event characteristic now has the access callback required by ESP-IDF 6.0.2. This fixed the startup reboot loop caused by `ble_gatts_count_resources rc=3`.

The frozen UUIDs, GATT characteristic flags, frame format, 12-byte fragmentation payload, and ATT write-with-response behavior were not intentionally changed.

## Existing verification evidence

Before the final commit request, the following evidence existed:

- Python host wrapper: `1 passed, 18 subtests passed`.
- Native host suite: 9 of 9 native C suites passed.
- Focused GATT edge executable passed.
- Ad-hoc concurrency and assertion-disabled mutex checks passed.
- Independent pure core/GATT review passed.
- Independent mutex-fix review passed.
- Independent notify-only access-callback review passed.
- ESP-IDF incremental builds completed successfully.

Do not claim that the complete native suite ran after the final notify-only callback change or immediately before commits. It did not. The user explicitly requested no test before committing.

## Flash and runtime sequence

1. The first development image flashed successfully but entered a reboot loop after `OMA_BOOT_READY`.
2. Serial output showed `ble_gatts_count_resources rc=3` and `OMA_SERVICE_FAILED`.
3. Root cause: NimBLE requires every characteristic definition to have a non-null access callback. The notify-only event characteristic omitted it.
4. The event callback fix was reviewed, built, and app-only flashed.
5. The corrected image then logged `OMA_SERVICE_READY` and advertised successfully.
6. A physical BLE tracer passed scan, connect, service discovery, characteristic-property checks, status-prefix read, and notification subscription.
7. The tracer repeatedly received successful write responses for fragments 1–4 of a five-fragment canonical interaction request.
8. On fragment 5, Bleak/WinRT failed with:

   ```text
   OSError: [WinError -2147023673] El usuario ha cancelado la operación.
   ```

9. No ACK notification arrived after the final-fragment error.
10. A tiny native controller probe fed the exact five tracer fragments into production `oma_gatt_controller.c`, `oma_ble_fragment.c`, and `oma_protocol.c`. All fragments passed, and fragment 5 returned `OMA_GATT_COMMAND_QUEUED` with protocol status 0.
11. A subsequent status-prefix read showed flags `0`, so the core remained idle. The final frame did not reach normal application processing.
12. A hypothesis that synchronous `ble_npl_callout_stop()` blocked the final ATT response was tried. The timer stop was skipped only for `OMA_GATT_COMMAND_QUEUED`, then an incremental image was built and app-only flashed.
13. The same final-fragment cancellation occurred. The hypothesis was false.
14. The ineffective timer change was reverted in source before commit. It is **not** in HEAD.

### Important source/image mismatch

OMA-B currently runs the experimental image that skipped the successful-final timer stop. HEAD has the experiment reverted. `build-clean-20260823/oma.bin` was generated before that source revert, so the current build artifact does not match HEAD.

Do not reuse the existing application binary as proof of current source. The next source change must be followed by one incremental build before flashing.

The experimental timer change did not improve behavior, but it was narrow and did not write NVS, bootloader, or partition-table data.

## Current physical BLE evidence

Passed on OMA-B:

- Boot to `OMA_BOOT_READY`
- NimBLE service startup to `OMA_SERVICE_READY`
- BLE advertisement discovery
- BLE connection
- Frozen service and characteristic discovery
- Characteristic flags: command write, event notify, status read
- Status prefix: protocol 1, firmware 0.1.0, schema 1, flags 0
- Notification subscription
- Write-with-response for fragments 1–4

Not passed or not proven:

- Final fragment ATT success
- Command admission on physical hardware
- ACK notification
- Disconnect/reconnect stale-response isolation on physical hardware
- Full 26-byte status read through the Windows client

Windows returned exactly 22 status bytes, one ATT payload at MTU 23. The firmware status reader supports offsets and holds 26 bytes, but Bleak/WinRT did not issue a Read Blob follow-up. Treat the 26-byte physical status read as unproven, not failed firmware behavior.

## Recommended next action

Do one instrumented hardware pass. Do not run the broad suite unless the user asks.

1. Add focused logging in `oma_command_access()` in `firmware/main/oma_ble_service.c`:
   - connection handle;
   - `context->offset`;
   - flattened value length;
   - fragment transfer ID, index, count, and chunk length;
   - `outcome.result`;
   - `outcome.fragment_status`;
   - `outcome.protocol_status`;
   - final ATT result;
   - markers immediately before and after `ble_npl_callout_stop()`.
2. Keep protocol bytes, UUIDs, flags, and controller logic unchanged during this diagnostic.
3. Incrementally build once. Do not reuse the stale `oma.bin`.
4. Re-enumerate COM ports. Ask the user to confirm only OMA-B is connected and explicitly authorize app-only flashing.
5. App-only flash with `idf.py ... app-flash`; do not erase the full flash or write NVS.
6. Capture serial while running the BLE tracer. A useful method is to open COM6 first and keep it open during the BLE operation. Opening COM6 can reset OMA-B, so wait for `OMA_SERVICE_READY` before starting the tracer. This avoids losing the exact final-fragment logs.
7. Send one paced deterministic five-fragment request and record both serial and WinRT results.
8. Use the logs to fix the actual service-layer failure. Remove temporary verbose logging after the root cause is known.
9. Build and request explicit authorization before any final corrective reflash.
10. Repeat the minimal smoke: boot, advertise, connect, discover, status read, subscribe, all write responses, ACK notification, disconnect, reconnect, and no stale notification.

## Build and flash commands

Correct incremental build command from the repository root:

```bash
cmd.exe /d /c 'call scripts\build-firmware-fast.cmd'
```

Correct app-only flash shape after explicit approval:

```bash
cmd.exe /d /c 'set MSYSTEM=&set PYTHONPATH=&set PYTHONHOME=&set IDF_TOOLS_PATH=%CD%\.tools\espressif&call %CD%\.tools\esp-idf-v6.0.2\export.bat >nul&&%CD%\.tools\espressif\python_env\idf6.0_py3.11_env\Scripts\python.exe %CD%\.tools\esp-idf-v6.0.2\tools\idf.py -C %CD%\firmware -B %CD%\build-clean-20260823 -p COM6 app-flash'
```

Recheck the actual port before using this command.

## Constraints

- Optimize for time-to-working OMA-B hardware.
- Do not access OMA-A.
- Avoid repeated ESP-IDF builds because they slow the PC. Build once after the diagnostic source is ready.
- Do not flash without immediate explicit authorization.
- Keep host, build, and physical-device evidence separate.
- Do not silently change the frozen BLE/GATT protocol.
- Do not erase NVS or full flash as an error-recovery shortcut.
- Preserve recovery artifacts.
- Keep temporary BLE packages and diagnostic scripts outside the repository and remove them after use.
- The user prefers practical execution and concise ASD-STE100 Simplified Technical English.
