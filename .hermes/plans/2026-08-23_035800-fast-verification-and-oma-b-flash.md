# Fast Verification and OMA-B Flash Implementation Plan

> **For Hermes:** Use subagent-driven-development skill to implement this plan task-by-task.

**Goal:** Complete the remaining software gates and reach a controlled OMA-B-only flash within a maximum of two hours.

**Architecture:** Use one persistent ESP-IDF build directory for incremental work. Freeze the source before one final clean build in that same directory so ccache can reuse compiled ESP-IDF objects. Keep host verification, independent review, backup verification, target identification, and the physical write as separate gates.

**Tech Stack:** ESP-IDF 6.0.2, ESP32-S3, native Windows `cmd.exe`, Ninja, ccache 4.12.1, Zig 0.16.0, Python 3.11, pytest, esptool.

---

## Time budget

| Elapsed time | Work | Exit condition |
|---:|---|---|
| 0-10 min | Freeze the fast development loop | Nine-suite runner is complete; no clean build starts |
| 10-35 min | Resolve critical review findings | No open critical or high-severity issue |
| 35-55 min | Run final host verification | Nine C suites and Python tests pass |
| 55-80 min | Run one final clean firmware build | Current-source ELF and BIN pass size checks |
| 80-95 min | Verify backup and isolate OMA-B | Backup matches; OMA-A is unplugged; one target remains |
| 95-105 min | Explicit physical-write approval | User confirms the isolated target and approves flash |
| 105-120 min | Flash and smoke-test OMA-B | Boot and service readiness are captured, or rollback gate closes |

Do not spend time on UI polish, new features, repository cleanup, commits, or minimal-build experiments before the first controlled flash. These items are outside the critical path.

## Current facts

- The current incremental firmware build passes.
- `build-clean-20260823/oma.bin` was generated from the latest registered source.
- Current image size: `0x72ee0`; app partition free space: 55%.
- A fresh ESP-IDF build used 1,203 steps because `Minimal build - OFF`.
- The measured ccache hit rate was only 0.17% during the first fresh directory build.
- A same-directory incremental rerun needed only ten steps.
- Eight native C suites pass together.
- The state-store suite passes separately and must be added to the combined runner.
- Python host tests pass, with only a pytest cache-permission warning.
- The Phase 0 archive and the verified OMA-B backup are preserved.
- OMA-A and OMA-B have not been accessed during implementation.
- The working tree is uncommitted. Do not commit or push unless the user requests it.

---

### Task 1: Freeze the fast development loop

**Objective:** Make each edit-to-build cycle use seconds or minutes instead of another full ESP-IDF compilation.

**Files:**
- Modify: `tests/host/run_native_c_tests.py`
- Do not modify production CMake or source while an acceptance build is active.

**Step 1: Add the state-store suite to the deterministic runner**

Add `oma_state_store` with these sources:

```text
tests/host/test_oma_state_store.c
firmware/main/oma_state_store.c
firmware/main/oma_core.c
firmware/main/oma_protocol.c
```

Expected final runner summary:

```text
PASS 9 native C host suites
```

**Step 2: Use only the existing build directory during development**

Use:

```text
build-clean-20260823
```

Do not create another build directory before the final flash gate. A different absolute build path reduces ccache reuse.

**Step 3: Use incremental builds only while fixes are active**

Run the native Windows ESP-IDF command with:

```text
MSYSTEM=
PYTHONPATH=
PYTHONHOME=
IDF_TOOLS_PATH=C:\Users\marodriguez\Desktop\Martin\Proyectos\Dev\oma\.tools\espressif
```

Use these IDF arguments:

```text
-C C:\Users\marodriguez\Desktop\Martin\Proyectos\Dev\oma\firmware
-B build-clean-20260823
-D SDKCONFIG=sdkconfig.clean-20260823
-D SDKCONFIG_DEFAULTS=sdkconfig.defaults
build
```

Do not use `fullclean` after each source change.

**Step 4: Keep the final clean build until the source is frozen**

A source, CMake, defaults, partition, or asset change after a clean build invalidates that build as acceptance evidence.

**Step 5: Defer minimal-build changes**

ESP-IDF currently builds many unrelated components. A future optimization can limit `COMPONENTS` to `main` and recursive dependencies. Do not introduce this CMake change before the immediate flash because it needs its own clean verification and can consume the remaining two-hour window.

**Verification:** A no-change incremental build reaches `Project build complete` without compiling 1,203 source files again.

---

### Task 2: Close independent-review blockers

**Objective:** Fix only defects that can corrupt state, break BLE, or make flashing unsafe.

**Files likely to change:**
- `firmware/main/oma_ble_service.c`
- `firmware/main/oma_gatt_controller.c`
- `firmware/main/oma_core.c`
- `firmware/main/oma_state_store.c`
- Corresponding files under `tests/host/`

**Step 1: Collect the three existing review reports**

Review areas:

1. Protocol, fragments, and GATT controller
2. NimBLE adapter and ESP-IDF runtime
3. Core state machine

Treat those reviews as advisory if they read files before the latest state-store and app changes.

**Step 2: Rank findings**

Block the flash for:

- Shared-controller races between the application task and NimBLE callbacks
- Notification state that can remain stuck after an immediate send failure
- Out-of-bounds memory access
- Missing canonical validation
- Wrong frozen bytes or UUIDs
- Interaction-result authorization errors
- A persistence failure that can replace the last valid record
- Unsupported-schema handling that silently overwrites state

Do not block the first controlled flash for naming, comments, formatting, UI polish, or non-critical future tests.

**Step 3: Fix each blocker with RED-GREEN tests**

For portable logic:

1. Add one focused failing host test.
2. Confirm the expected failure.
3. Apply the smallest production fix.
4. Confirm the focused test passes.

For ESP-IDF-only callback behavior, use the incremental firmware build as the compile and link gate. Do not start a fresh build directory.

**Step 4: Freeze the source**

After the last blocking fix:

- Stop editing production files.
- Record the file inventory.
- Dispatch one final read-only review of the frozen snapshot.
- Do not accept an earlier review if its reviewed files changed later.

**Verification:** No critical or high-severity review issue remains. All review findings have exact disposition: fixed, non-blocking, or deferred.

---

### Task 3: Run final host verification

**Objective:** Prove all portable behavior before any new clean firmware build or device access.

**Files:**
- Test: `tests/host/run_native_c_tests.py`
- Test: all files under `tests/host/`

**Step 1: Run all native C suites**

```bash
.tools/host-tests/Scripts/python.exe tests/host/run_native_c_tests.py
```

Expected:

```text
PASS 9 native C host suites
```

Required flags remain:

```text
-std=c11 -Wall -Wextra -Werror
```

**Step 2: Run Python host tests without cache writes**

```bash
PYTHONDONTWRITEBYTECODE=1 .tools/host-tests/Scripts/python.exe -m pytest -q -p no:cacheprovider tests/host
```

Expected:

```text
1 passed
18 subtests passed
```

The exact count can increase if focused review tests are added. Zero failures are required.

**Step 3: Run static checks**

```bash
git diff --check
git status --short
```

Do not treat untracked firmware files as absent from review. Review the files directly.

**Go/no-go:** Any host-test failure closes the flash gate.

---

### Task 4: Run one final clean build with warm ccache

**Objective:** Produce acceptance artifacts from the frozen source without paying the cold-cache cost of a different build path.

**Files:**
- Generated: `build-clean-20260823/`
- Generated: `firmware/sdkconfig.clean-20260823`

**Step 1: Confirm the source is frozen**

Do not start this task while any agent can edit production files.

**Step 2: Show ccache status**

```bash
.tools/espressif/tools/ccache/4.12.1/ccache-4.12.1-windows-x86_64/ccache.exe --show-stats
```

**Step 3: Clean the existing acceptance directory**

Run `idf.py fullclean` against `build-clean-20260823`. Keep the same absolute build path so ccache keys can match the objects compiled in the previous run.

**Step 4: Build once**

Use native Windows `cmd.exe`. Clear `MSYSTEM`, `PYTHONPATH`, and `PYTHONHOME`. Use the same `IDF_TOOLS_PATH`, SDKCONFIG path, defaults, and build directory as Task 1.

**Step 5: Preserve proof**

Require all of the following:

- Native Windows environment activation succeeds.
- CMake reaches configuration.
- Ninja reaches its final step.
- Exit code is zero.
- `build-clean-20260823/oma.elf` exists.
- `build-clean-20260823/oma.bin` exists.
- ESP-IDF reports the binary size.
- The image fits the app partition.

**Time-box:** If a warm-cache clean build is still running after 20 minutes, inspect progress once. Do not restart it unless it has failed or stopped making progress.

**Go/no-go:** Any compile, link, image, or partition error closes the flash gate.

---

### Task 5: Reverify recovery evidence

**Objective:** Prove that OMA-B can be restored before a physical write.

**Files:**
- Source backup: `tests/device/evidence/oma-b/flash-backup-20260822-214416/oma-b-full-flash.bin`
- Source manifest: `tests/device/evidence/oma-b/flash-backup-20260822-214416/manifest.json`
- Archive: `C:\Users\marodriguez\Desktop\Martin\Proyectos\Dev\oma-archive\phase0-20260823`

**Step 1: Verify backup size**

Expected full-flash size:

```text
16777216 bytes
```

**Step 2: Recalculate SHA-256**

The live source, archived copy, and manifest must agree with:

```text
2dfa81298d2a045d132560237f109c02aa57dbfc2c057fdd2818f151239e90d5
```

Do not use the earlier incorrect narrative hash.

**Step 3: Stop on any mismatch**

Do not flash if a file is missing, has the wrong size, or has a different hash.

**Verification:** Backup size and all required hashes match in one current check.

---

### Task 6: Isolate and identify OMA-B

**Objective:** Make accidental OMA-A selection impossible.

**User physical steps:**

1. Disconnect OMA-A from USB and power.
2. Move OMA-A away from the work area.
3. Read the physical label on OMA-B.
4. Connect only OMA-B.
5. Confirm in the chat: `Only OMA-B is connected.`

**Agent steps after that confirmation:**

1. Enumerate serial ports once.
2. Require exactly one new ESP32-S3 target port.
3. Perform only the minimum read-only chip check needed to confirm ESP32-S3.
4. Do not reproduce a hardware identifier in the report.

**Go/no-go:** More than one candidate port, an ambiguous label, a wrong chip, or a connected OMA-A closes the flash gate.

---

### Task 7: Obtain the physical-write approval

**Objective:** Create an explicit approval boundary immediately before the first write.

Show the user this compact gate report:

```text
Host C suites: PASS
Python host tests: PASS
Independent review: PASS, no blocking findings
Final clean build: PASS
ELF/BIN and size check: PASS
Backup size/hash: PASS
Target: only physically confirmed OMA-B connected
OMA-A: disconnected
```

Then ask:

```text
Confirm that I can flash the identified OMA-B now.
```

Do not treat the earlier broad implementation approval as this final physical-write confirmation.

---

### Task 8: Flash and smoke-test OMA-B

**Objective:** Write the verified image to OMA-B once and collect minimum boot evidence.

**Step 1: Flash once**

Use the explicit confirmed port:

```text
idf.py -C firmware -B build-clean-20260823 -p <OMA-B-PORT> flash
```

Do not use automatic port selection.

**Step 2: Capture boot evidence**

Run the device boot test or a bounded serial capture. Require these messages:

```text
OMA_BOOT_READY
OMA_SERVICE_READY
```

Also record reset behavior and absence of an immediate crash or reboot loop.

**Step 3: Run the minimum BLE smoke test**

Verify:

- Oma service advertising is visible.
- The fixed 26-byte status can be read.
- One valid fragmented command can be written with response.
- One event notification can be received.
- Disconnect causes advertising to restart.

Do not claim button, display, or full board UX verification unless those tests are performed physically.

**Step 4: Stop on first material failure**

Do not erase or repeat writes blindly. Preserve the serial and tool output first.

---

### Task 9: Rollback gate

**Objective:** Restore OMA-B safely if the custom image cannot boot or remain recoverable.

Rollback is a second physical write. Obtain explicit approval before it.

Use the verified full-flash image only. Write it at offset `0x0` with esptool after the port and chip are reconfirmed. Recalculate the backup hash immediately before the restore command.

After restore:

- Capture boot output.
- Confirm the known baseline behavior.
- Do not access OMA-A.

---

## Build-speed policy after the first flash

After the first controlled flash, make these improvements in a separate task:

1. Test an ESP-IDF component allowlist based on `main` and recursive requirements.
2. Compare clean step count, elapsed time, image size, and behavior with the full build.
3. Keep minimal-build mode only if the same host, firmware, and BLE tests pass.
4. Configure ccache for safe cross-directory reuse only after testing reproducibility.
5. Add a native Windows build wrapper that uses one fixed build directory and preserves complete logs.
6. Keep incremental builds for development and one clean build for release acceptance.

## Final acceptance boundary

The two-hour target is to reach one controlled OMA-B flash and minimum boot/BLE evidence. It is not enough time to claim complete display, six-button, or full dual-badge UX verification unless those physical checks also finish.
