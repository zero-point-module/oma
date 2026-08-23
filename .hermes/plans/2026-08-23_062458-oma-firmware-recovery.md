# Oma Firmware Recovery and F3 Implementation Plan

> **For Hermes:** Load `pear-solana-badge`, `systematic-debugging`, `test-driven-development`, and `background-agent-orchestration`. Load `requesting-code-review` before any proposed commit.

**Goal:** Build, flash, and prove one safe OMA-A firmware image from the exact current source, then continue toward full firmware conformance without repeated clean builds or speculative fixes.

**Architecture:** Firmware work uses one detached worktree and one persistent ESP-IDF build directory. Host tests, ESP-IDF builds, and physical-device evidence stay separate. The first physical client is the supported macOS Omaway BLE path, not Windows Bleak.

**Tech Stack:** ESP-IDF 6.0.2, ESP32-S3 N16R8, NimBLE GATT, C11, EIM 0.18.0, CMake, Ninja, ccache, Apple Clang, `bare-bluetooth-apple` 0.4.0, and the frozen Oma wire contract version 1.

---

## 1. Non-negotiable Safety Rules

- OMA-A is the only device assigned to this Mac firmware session.
- Do not access OMA-B; it remains with the partner.
- Before each flash, enumerate connected serial devices again.
- The user must confirm that only OMA-A is connected.
- The user granted standing permission for safe OMA-A app-only flashes in this session. Full erase, NVS erase, bootloader writes, and partition-table writes remain prohibited without separate explicit approval.
- Use `app-flash` unless the bootloader or partition table changed.
- Do not erase NVS or full flash as a repair shortcut.
- Do not change UUIDs, characteristic flags, canonical bytes, or BLE fragment rules during diagnosis.
- Do not reuse a binary that does not match the current source snapshot.
- Do not commit, push, merge, or open a PR without explicit user approval.
- Preserve source, build, flash, and device evidence. A full-flash backup is not required for this session by user decision.
- Remove temporary diagnostic logging after root cause verification.

## 2. Exact Source Scope

Repository:

```text
$REPO
```

Firmware worktree:

```text
$REPO/.worktrees/firmware-recovery
```

Source snapshot:

```text
commit 761a96bed5a7427160d19f285b6b0d5903b748eb
tree   3d9d640db9eb590df49094e9f9c3f1c604f9b931
parent 74eac8d24eb4c0f10342a354d94a1379c0aeab21
```

Local `main`, local `origin/main`, and GitHub `main` all resolved to this commit during preflight.

The firmware worktree remains detached. It now contains the uncommitted candidate under review; no branch, commit, push, or PR has been created.

## 3. Verified Starting Evidence

### Host behavior

At commit `761a96b`:

- 9 of 9 native C suites compiled with:
  - C11;
  - `-Wall -Wextra -Werror -pedantic`;
  - Apple Clang 21.0.0.
- 9 of 9 native C suites passed.
- The same 9 suites passed under AddressSanitizer and UndefinedBehaviorSanitizer.
- macOS leak-detection mode is unsupported. It was disabled for the successful sanitizer run.
- The focused GATT edge suite confirms that the pure production controller accepts the final fragment and returns `OMA_GATT_COMMAND_QUEUED`.

These results do not test ESP-IDF, NimBLE, radio behavior, or the physical badge.

### Physical Windows evidence from the handoff

OMA-B previously:

- booted;
- started the frozen service;
- advertised;
- connected;
- exposed the expected GATT characteristics;
- returned the first 22 status bytes;
- accepted write-with-response for fragments 1 through 4.

WinRT canceled the fifth write. No ACK arrived.

The running OMA-B image contains a reverted timer experiment and does not match current source. It is evidence only. Do not reuse its binary.

### Local hardware state

At Mac preflight:

- no OMA serial device was connected;
- no local copy of `oma-b-full-flash.bin` was found;
- Docker was installed but inactive;
- ESP-IDF was absent;
- an Arduino ESP32-S3 compiler existed but was not the IDF-managed compiler and will not be mixed into this build.

## 4. Important Technical Decisions

### 4.1 Test the supported Mac client first

The judged BLE client is Omaway on macOS through `bare-bluetooth-apple`.

Windows Bleak is not the product target. Keep its cancellation as useful evidence, but do not optimize firmware for WinRT before the macOS path reproduces the failure.

### 4.2 One confirmed NimBLE adapter defect comes first

ESP-NimBLE revision `5d8b70207a6324f45d9f548ff57ec3b154afccdd` is used by ESP-IDF 6.0.2.

For a non-zero Read Blob offset, NimBLE:

1. gives the application callback a new empty mbuf;
2. expects the callback to append the complete characteristic value;
3. applies the requested offset after the callback returns.

Current `oma_status_access()` passes `context->offset` into `oma_gatt_read_status()` and appends only the suffix. NimBLE then applies the same offset again.

Impact:

- the exact 26-byte status read is not conformant at ATT MTU 23;
- a Read Blob continuation can fail with invalid offset;
- the supported Omaway client can fail before it reaches command transfer;
- a prior GATT read failure can also disturb later client operations.

Do not change this blindly. First run the actual macOS client against the current badge image and record the RED result.

### 4.3 Do not guess at the final-fragment cause

The controller path is green. The remaining boundary is:

```text
CoreBluetooth or WinRT
-> ATT Write Request
-> NimBLE ATT server
-> oma_command_access
-> controller mutex
-> oma_gatt_command_write
-> callout handling
-> callback return
-> ATT Write Response
-> app task
-> ACK queue
-> notification
```

If macOS still loses the final write after the status fix, add one instrumented pass. Do not apply another speculative timer or queue change.

### 4.4 Preserve the incremental build cache

Use one stable build directory:

```text
$HOME/Library/Caches/oma/build-firmware
```

Use one scoped ccache:

```text
$HOME/Library/Caches/oma/ccache
max_size=2.0 GB
compression=true
compression_level=1
```

Normal source changes use `idf.py app`. `idf.py` and Ninja are incremental.

Do not run `clean`, `fullclean`, `set-target`, or create a new date-named build directory during normal work.

## 5. Evidence Gates

| Gate | Current state | Required next evidence |
|---|---|---|
| F1 — recoverable boot | Passed on OMA-A | App-region readback exists; repeated app-only flashes and cold/warm boots pass without NVS, bootloader, or partition writes |
| F2 — frozen codec | Passed in final reviewed candidate | 19 strict C11 suites and the same 19 ASan/UBSan suites pass, including shared vectors, session tracking, display cleanup, UI startup, and timeout dispatch |
| F3 — minimal Oma GATT | Passed on OMA-A | Exact 26-byte status, five request writes, ACK notification, partial disconnect/reconnect isolation, and final disconnect cancellation pass |
| F4 — state safety | Host-complete, device-partial | Atomic candidate persistence, corrupt/unsupported state rejection, replay/sequence/queue tests pass; deliberate physical NVS-failure injection remains pending |
| F5 — board UX | OMA-A acceptance passed; wider gate deferred | ILI9341 Omay display, all six buttons, peer list, repeated open/cancel, outgoing greet with logical ACK, unavailable result, dismissal, and BLE coexistence pass; user deferred the 30-minute soak, and OMA-B remains unavailable |

Current app-only candidate:

```text
oma.bin bytes: 894032
sha256: e81f8a56aa613a0d6e987a0af8532ba2e20f8f1ca3f1fd4e7bfa70698ce8bdc1
app partition free: 15%
```

Do not report a later gate as complete because an earlier host-only test passed.

## 6. Parallel Work Design

### Critical path owner

Owns only:

- toolchain;
- exact firmware worktree;
- actual macOS F3 reproduction;
- smallest confirmed fix;
- app build;
- source/image evidence;
- OMA-A flash and smoke test.

### Read-only audit lanes

Independent reviewers cover:

1. GATT and final-fragment data flow;
2. build and cache efficiency;
3. firmware architecture and contract conformance;
4. flash, recovery, and evidence safety.

Audit agents do not edit files or run builds.

### Parallelization rule

Parallelize read-only review and independent host tests. Do not let two workers edit:

- `firmware/main/oma_ble_service.c`;
- `firmware/main/app_main.c`;
- CMake files;
- build scripts;
- the same test file.

One integrator owns all critical-path edits.

## 7. Fast Build Rules

### Source-only change

Examples:

- `oma_ble_service.c`;
- `oma_gatt_controller.c`;
- `app_main.c`.

Expected action:

- compile the changed translation unit;
- rebuild the `main` component archive;
- relink the app;
- regenerate `oma.bin`.

Use `idf.py app`.

### Header change

A header change recompiles each translation unit that includes it. Avoid changing shared headers during a hardware diagnostic unless the root cause requires it.

### Configuration or build-graph change

Changes to `sdkconfig.defaults` or `CMakeLists.txt` can reconfigure CMake and rebuild more files. Keep them out of the first diagnostic.

### Full cache invalidation

Use `fullclean` only when one of these facts changes:

- ESP-IDF version;
- chip target;
- CMake generator;
- incompatible build-directory configuration;
- proven stale or corrupt CMake state.

A failed application test is not a reason to fullclean.

## 8. Execution Tasks

### Task 0: Install and verify the exact Mac toolchain

**Objective:** Create one reproducible ESP-IDF 6.0.2 environment without changing repository source.

**Installed prerequisites:**

- `libslirp 4.9.3`;
- `dfu-util 0.11`;
- `cmake 4.4.2`;
- `ccache 4.13.6`.

**EIM:**

```text
version: v0.18.0
archive SHA-256: 6f266f3363a473dd353789d779bd084833872c0bbf647b1d2c48ecaef784b93b
```

Install only ESP-IDF `v6.0.2` and target `esp32s3`. Remove temporary archives after installation.

**Verification result:**

- EIM completed successfully.
- ESP-IDF reports `v6.0.2` at commit `7101770dc6db2667b3c477cc31365dd1acd6db4e`.
- Managed Python: `3.14.3`.
- Managed Xtensa compiler: `15.2.0` (`esp-15.2.0_20251204`).
- Managed Ninja: `1.12.1`.
- Managed CMake: `4.0.3`.
- Managed esptool: `5.3.1`.
- ccache reports a 2 GiB cap under `$HOME/Library/Caches/oma/ccache`.

### Task 1: Seed the persistent build cache from exact HEAD

**Objective:** Prove that current source builds on the Mac before any firmware edit.

**Source:**

```text
$REPO/.worktrees/firmware-recovery
```

**Build output:**

```text
$HOME/Library/Caches/oma/build-firmware
```

**Configuration:**

- `SDKCONFIG` lives inside the build cache;
- `SDKCONFIG_DEFAULTS` points to tracked `firmware/sdkconfig.defaults`;
- target comes from `sdkconfig.defaults`;
- ccache is enabled;
- target is `app`, not full project build.

**Win:** Current `761a96b` produced a fresh Mac-built app, ELF, map, and size report without source changes.

**Exact command shape:**

```bash
source $HOME/.espressif/tools/activate_idf_v6.0.2.sh
export CCACHE_DIR=$HOME/Library/Caches/oma/ccache
export IDF_CCACHE_ENABLE=1
idf.py --ccache \
  -C $REPO/.worktrees/firmware-recovery/firmware \
  -B $HOME/Library/Caches/oma/build-firmware \
  -D SDKCONFIG=$HOME/Library/Caches/oma/build-firmware/sdkconfig \
  -D SDKCONFIG_DEFAULTS=$REPO/.worktrees/firmware-recovery/firmware/sdkconfig.defaults \
  app
```

**Verified result:**

- app-only build: passed;
- `oma.bin`: 471,088 bytes (`0x73030`);
- app partition: 1,048,576 bytes (`0x100000`);
- reported free space: 55%;
- immediate no-change rebuild: 0.839 seconds;
- no-change binary hash: identical.

### Task 2: Record source-to-image identity

**Objective:** Make stale-image reuse impossible.

Record:

- Git HEAD;
- Git tree;
- working-tree diff hash or clean status;
- ESP-IDF commit/version;
- sdkconfig hash;
- app binary SHA-256;
- ELF SHA-256;
- app size;
- build command;
- ccache statistics;
- build result.

Do not call this candidate flashable after a later source edit. Rebuild once after every accepted source change.

**Current clean-snapshot record:**

```text
firmware commit  761a96bed5a7427160d19f285b6b0d5903b748eb
firmware tree    3d9d640db9eb590df49094e9f9c3f1c604f9b931
ESP-IDF commit   7101770dc6db2667b3c477cc31365dd1acd6db4e
NimBLE commit    5d8b70207a6324f45d9f548ff57ec3b154afccdd
oma.bin SHA-256  4330538a018488fd534097912050d1bbd4e680242f68110b82dabc826eacc702
oma.elf SHA-256  ffd45385c4037ae818768dc6f4422aa9ef0f5a51820f7c9ca9818194a2a183e5
sdkconfig SHA-256 cf984e4ca9ebb8e626a77e9910d9ac346ba45f71cd60937d81f42e3064be2816
partition SHA-256 7f00b6c042a89b15b0cac534f82ed988caf29278ff5700b0c511eb1b5bb7c820
```

This is a build baseline. It is not yet approved for flashing and does not include the status-read correction.

### Task 3: Run the supported macOS BLE RED test before flash

**Objective:** Learn whether the running experimental image fails on the actual product client.

**User actions:**

1. Keep OMA-B with the partner and outside this session.
2. Set OMA-A's USB data switch to CH340/UART.
3. Connect OMA-A with a data cable.
4. Confirm that OMA-A is the only Oma connected to this Mac.
5. Approve the macOS Bluetooth permission prompt if it appears.

**Agent actions:**

1. Enumerate serial devices.
2. Identify CH340 VID:PID `1A86:7523`.
3. Read the ESP32-S3 controller MAC without writing flash.
4. Require OMA-A controller MAC `<OMA_A_CONTROLLER_MAC>` unless the user explains a hardware change.
5. Capture serial boot through `OMA_SERVICE_READY`.
6. Run a temporary Bare/CoreBluetooth tracer through the existing Omaway `BleLink`.
7. Require the tracer to request the full 26-byte status.
8. Do not send a command if status validation fails.

**Expected RED:** The current image can fail the 26-byte status read because the service double-applies the ATT offset.

If the full 26-byte read passes, stop and re-evaluate the source model before changing status code.

### Task 4: Fix the status Read Blob contract with TDD

**Objective:** Make the characteristic callback provide one complete 26-byte value and let NimBLE apply offsets.

**Files:**

- Modify: `firmware/main/oma_ble_service.c:146-178`.
- Modify or add a focused status-access regression under `tests/host/` or an ESP-IDF test seam.

**RED:** The regression models a first read at offset 0 and a Read Blob continuation at offset 22. Current service behavior must fail the continuation contract.

**GREEN:** The callback appends the complete status value for each read access. It does not slice by `context->offset` itself.

**Verification:**

1. focused regression;
2. all 9 host suites;
3. sanitizer suites;
4. `idf.py app` incremental build;
5. no protocol bytes or GATT flags changed.

### Task 5: Preserve the app-only safety boundary

**Objective:** Keep the first Mac flash limited to the replaceable application region.

The user explicitly waived a local full-flash backup because the device content is replaceable. A slow 115200-baud readback was stopped at 8.7%, renamed as incomplete, and must never be used as recovery evidence.

Before the first Mac flash:

1. identify OMA-A by USB identity and controller MAC;
2. verify the generated app offset is `0x10000`;
3. verify the app partition capacity is `0x100000`;
4. verify the candidate app fits;
5. record the candidate source and app hashes;
6. use only `app-flash` with the explicit current port.

### Task 6: Request and perform one app-only flash

**Objective:** Flash the first source-matched candidate without changing bootloader, partition table, or NVS.

Preflight:

- candidate source and binary hashes recorded;
- build completed after the last source edit;
- only OMA-A connected;
- port re-enumerated;
- controller MAC confirmed;
- no bootloader or partition-table change;
- immediate explicit user approval received.

Then use only `idf.py ... app-flash` with the explicit port.

Do not use:

- `flash`;
- `erase-flash`;
- `fullclean`;
- automatic first-port selection;
- an old `oma.bin`.

### Task 7: Prove F3 on macOS

**Objective:** Pass the minimal physical Oma GATT gate with the supported client.

Keep serial capture open. Wait for:

```text
OMA_BOOT_READY
OMA_SERVICE_READY
```

Run the deterministic tracer and require:

1. advertisement discovery;
2. connection;
3. frozen service discovery;
4. exact characteristic properties;
5. full 26-byte status;
6. notification subscription;
7. five paced write-with-response successes;
8. command admission;
9. canonical ACK notification;
10. expected ACK relationship fields;
11. status flag change where applicable;
12. disconnect;
13. reconnect;
14. no stale notification from the prior generation.

Save serial, client, source, binary, and device identity as one evidence set.

### Task 8: Instrument the final-fragment path only if macOS still fails

**Objective:** Locate the first boundary that does not complete.

Add temporary `[OMA_F3]` records for:

- connection handle;
- GATT operation and offset;
- flattened value length;
- transfer id, index, count, and chunk length;
- controller result;
- fragment status;
- protocol status;
- marker before and after callout stop;
- final ATT result;
- GAP disconnect status and reason;
- command pop;
- core result;
- response queue result;
- notification call result;
- notification TX callback status;
- reset reason.

Change no behavior in the same pass.

Build once with `idf.py app`. Record new hashes. Request a new explicit flash approval. Repeat one deterministic request.

Rank hypotheses from evidence. Test one variable at a time. After three failed behavior fixes, stop and review the architecture before a fourth attempt.

### Task 9: Reconcile the independent audit

**Objective:** Separate F3 blockers from later firmware work.

Classify findings as:

- **P0:** blocks safe build, flash, boot, full status, command admission, ACK, or persistence correctness;
- **P1:** blocks full routed `greet`, reconnect safety, or F4;
- **P2:** blocks UI, board integration, performance, or F5;
- **P3:** bounded cleanup only.

For each accepted finding:

1. reproduce with a failing test;
2. implement one root-cause fix;
3. run focused tests;
4. run related suites;
5. build only when hardware-facing code changed;
6. run independent review;
7. request approval before a commit.

## 9. Known High-Risk Audit Questions

The final audit must explicitly decide these items:

- Does `oma_status_access()` obey NimBLE long-read semantics?
- Can state mutation be acknowledged as applied when NVS persistence fails?
- Does total state corruption silently create a new Oma identity?
- Do response message IDs follow the required boot/process nonce plus counter format?
- Are all required inbound message types implemented, not only decoded?
- Can the firmware start and decide a `greet` from physical UI input?
- Can queue or notification failure strand later work?
- Are disconnect generations enforced from command receipt through response notification?
- Does every malformed frame fail at the first required validation stage?
- Is any test passing only because it bypasses the ESP-IDF/NimBLE adapter?

## 10. Reconciled Audit Findings

### P0 — fix before or during F3

1. **NimBLE status long-read contract is wrong.**  
   `firmware/main/oma_ble_service.c:146-178` slices the status by `context->offset`, but NimBLE applies the offset after the callback. This blocks a conformant 26-byte status read at MTU 23.

2. **State can be acknowledged before durable persistence succeeds.**  
   `firmware/main/app_main.c:172-206` lets `oma_core_receive_frame()` mutate state and build an APPLIED ACK. If `persist_core_state()` fails, the code logs the failure but still sends the ACK and publishes the new status. A reboot can then lose an accepted interaction or world sequence and allow repeated application. The fix must make durable state and APPLIED acknowledgment one transaction or roll back before any success response.

3. **Corrupt persisted state can silently replace the Oma identity.**  
   `firmware/main/app_main.c:82-120` creates a new identity whenever no valid state record is selected. It does not distinguish first boot, where both keys are absent, from corrupt or unsupported records. Corruption must fail closed into explicit recovery; it must not overwrite identity or replay history automatically.

### P1 — fix before full routed interaction/F4

4. **A synchronous notification-submit failure can wedge all later output.**  
   `firmware/main/oma_ble_service.c:269-303` sets `notify_in_flight` before `ble_gatts_notify_custom()`. If the call returns non-zero, the service logs only; it does not call `oma_gatt_notification_tx_result(..., false)`, clear the state, or schedule later work.

5. **An asynchronous notification-fragment failure discards the whole logical frame.**  
   `firmware/main/oma_gatt_controller.c:326-362` advances the outbound head and drops the frame on any failed fragment. A seven-fragment ACK can disappear after one failed first, middle, or final notification.

6. **Application-invalid ACK_REQUIRED frames can be silently dropped.**  
   `firmware/main/app_main.c:184-206` logs a non-OK `oma_core_receive_frame()` result but emits no ACK or ERROR even though the ATT write already succeeded.

7. **Firmware-generated message IDs violate the frozen format.**  
   `firmware/main/app_main.c:139-142` fills all eight bytes randomly. The contract requires four random boot-nonce bytes followed by a big-endian counter that starts at 1 and increments for the boot.

8. **The application layer implements only part of the decoded protocol.**  
   The codec recognizes all nine message classes, but `oma_core_receive_frame()` handles world events, interaction results, and interaction requests. HELLO, presence, peer list, ACK, ERROR, and the complete outbound UI-driven path need explicit owner behavior before the full route.

9. **Source-to-image identity was absent from the original handoff workflow.**  
   The new Mac baseline records commit, tree, toolchain, sdkconfig, ELF, binary, and partition hashes. A later source edit invalidates those candidate hashes until the next app build.

### P2 — F5 implementation gap

10. **Board and UI firmware are absent.**  
   The tracked firmware contains no ILI9341 driver, TCA9534 input, GPIO4 interrupt/pull-up, six-button path, LVGL owner task, or Omay adapter. F5 is not an audit-only fix; it is a separate implementation stream after F3 is stable.

### Confirmed positive controls

- Canonical codec consumes the shared vectors.
- Fragment and GATT queues are bounded to contract sizes.
- The final fragment is transactionally retained when the inbound queue is full.
- Disconnect clears connection-local queues, partial receive state, subscription state, and in-flight notification state.
- Connection generations reject stale application responses.
- Controller access is serialized without relying on enabled assertions.
- Current exact-source host suites pass strict compilation and sanitizer execution.
- The exact ESP-IDF 6.0.2 app builds and fits its current app partition.

### Unproven physical hypotheses

The source does not prove why WinRT canceled the final write. Keep these ranked probes, not fixes:

1. device reset, panic, watchdog, or host-task failure during final decode/queue admission;
2. GATT disconnect or supervision timeout before the ATT response reaches Windows;
3. a prior long-status read failure disturbing the Windows GATT operation queue;
4. client-side WinRT cancellation independent of firmware;
5. queue-full ATT error, unlikely for the first request after a clean connection.

The actual macOS product client and serial trace decide whether any final-fragment remediation is necessary.

## 11. Stop Conditions

Stop and ask the user if:

- more than one badge appears connected;
- OMA-A controller MAC does not match `<OMA_A_CONTROLLER_MAC>`;
- source changes after the candidate build;
- the candidate app exceeds the active app partition;
- a bootloader or partition change becomes necessary;
- NVS would need erasure;
- macOS Bluetooth permission is denied;
- the actual Mac client and serial evidence disagree;
- three root-cause fixes fail;
- a frozen protocol change appears necessary;
- an install, commit, push, or destructive action needs new approval.

## 12. Completion Standard

The immediate recovery task is complete only when:

- the exact current source builds reproducibly on this Mac;
- the source and app binary identities are recorded;
- an explicitly approved app-only flash succeeds;
- the supported macOS client reads all 26 status bytes;
- all five writes receive ATT success;
- OMA-A admits the command;
- the client receives and validates the ACK;
- disconnect and reconnect do not release stale output;
- the focused regression and related host tests pass;
- independent review finds no blocking issue in the changed slice.

This does not complete F4 or F5. Those gates require separate state-safety and board/UI evidence.
