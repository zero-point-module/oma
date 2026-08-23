<p align="center">
  <img src="assets/oma-header.png" alt="Oma, with two characters on each side" width="100%">
</p>

<p align="center">
  <strong>Two Omas. Two local gateways. One peer-to-peer path.</strong>
</p>

Oma is a peer-to-peer companion system for small computers that use Bluetooth Low Energy (BLE).

Each embedded computer runs the native **Oma** application. A nearby host computer runs **Omaway**, the Pear gateway. Omaway connects the local Oma to remote peers without a central application server.

The reference device uses an ESP32-S3. The reference Omaway host uses macOS on Apple silicon. The device and host boundaries support additional ports.

## Index

1. [How Oma works](#how-oma-works)
2. [Quick start](#quick-start)
3. [Target complete user flow](#target-complete-user-flow)
4. [Oma and Omay](#oma-and-omay)
5. [Protocol](#protocol)
6. [Directory structure](#directory-structure)
7. [Build from source](#build-from-source)
8. [Tests and verification](#tests-and-verification)
9. [Deployment and updates](#deployment-and-updates)
10. [Compatibility and limits](#compatibility-and-limits)
11. [Troubleshooting](#troubleshooting)
12. [License and acknowledgements](#license-and-acknowledgements)

## How Oma works

### System architecture

<p align="center">
  <img src="assets/diagrams/architecture.svg" alt="Oma architecture from Oma A through two Omaway peers to Oma B" width="100%">
</p>

| Component          | Responsibility                                                                          |
| ------------------ | --------------------------------------------------------------------------------------- |
| Oma                | Own the display, controls, local state, BLE peripheral, and interaction decisions.      |
| Omaway host        | Own the CLI, host Bluetooth, GATT operations, and host-worker IPC.                      |
| Omaway worker      | Own Pear updates, Corestore, Hyperswarm, Protomux, routing, and the world log.          |
| Pear world network | Discover Omaway peers, carry encrypted application frames, and replicate the world log. |

An Oma is not a Pear peer. Pear and Bare run on the host computer.

Omaway uses two separate network paths:

- the **updater path** distributes and applies Omaway releases;
- the **world path** carries `oma/1` messages and Hypercore replication.

The publisher Omaway is the only world-log writer. The reader Omaway opens the same Hypercore by its public key and never appends.

### BLE connection

**BLE** means Bluetooth Low Energy. It is the local link between one Oma and one Omaway.

<p align="center">
  <img src="assets/diagrams/ble-flow.svg" alt="BLE scan and connection flow between one Oma and Omaway" width="100%">
</p>

Omaway acts as the BLE central. The Oma acts as the BLE peripheral.

The Oma advertises one fixed BLE service. Omaway connects to a candidate, discovers the service, reads the 26-byte status value, validates the Oma ID, and subscribes to event notifications.

Use `--oma <id>` to require one exact Oma. If `--oma` is absent, Omaway locks to the first validated Oma for that process. A disconnect starts bounded reconnect delays of 1, 2, 4, and then 8 seconds.

### Message route

```text
Oma A
  → BLE
  → Omaway A
  → Hyperswarm and oma/1
  → Omaway B
  → BLE
  → Oma B
```

The response returns through the same route.

Omaway sends hop acknowledgements, retries bounded failures, rejects duplicates, and keeps the accepted interaction in the publisher world log.

### Data ownership

| Data                         | Owner                     |
| ---------------------------- | ------------------------- |
| Oma ID and local state       | Oma                       |
| BLE connection state         | Local Omaway host         |
| Remote Oma routes            | Omaway worker             |
| Accepted interaction history | Publisher world Hypercore |
| World events                 | Publisher world Hypercore |
| Omaway application version   | Pear release line         |

Pear OTA updates Omaway. It does not update Oma firmware.

## Quick start

### 1. Choose the installed release or source build

The Pear release line is:

```text
pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy
```

Install it with:

```bash
pear install pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy
```

Then verify the installed CLI:

```bash
omaway --version
omaway run --help
```

> [!IMPORTANT]
> The Pear link served Omaway `0.1.1` when this README was verified.
>
> Confirm that `omaway run --help` lists `--publisher`, `--world`, `--oma`, and `--storage`.
>
> If it does not, the release line still contains the earlier gateway build. Build and run the repository source until the complete-flow build is staged.

Build the complete-flow source locally:

```bash
cd omaway
npm ci
npm test
npm run lint
npm run make:darwin-arm64
cd ..
```

The standalone binary is:

```text
omaway/out/darwin-arm64/omaway
```

The source-flow commands below use this exact binary. Substitute `omaway` only
after you verify that the installed Pear release exposes the same complete
`run` interface.

### 2. Start Mac A as the publisher

```bash
./omaway/out/darwin-arm64/omaway run \
  --publisher \
  --storage "$HOME/.oma/publisher"
```

To require one exact local Oma:

```bash
./omaway/out/darwin-arm64/omaway run \
  --publisher \
  --storage "$HOME/.oma/publisher" \
  --oma <32-lowercase-hex-oma-id>
```

Type `status` after startup. Copy the `world=` value for Mac B.

The publisher keeps the same world key when it reuses the same storage directory.

### 3. Start Mac B as the reader

```bash
./omaway/out/darwin-arm64/omaway run \
  --world <WORLD_KEY_FROM_MAC_A> \
  --storage "$HOME/.oma/reader"
```

To require one exact local Oma:

```bash
./omaway/out/darwin-arm64/omaway run \
  --world <WORLD_KEY_FROM_MAC_A> \
  --storage "$HOME/.oma/reader" \
  --oma <32-lowercase-hex-oma-id>
```

The publisher and reader must use different storage directories. Two processes cannot open the same Corestore path.

### 4. Use the running console

Both roles support:

```text
status
help
quit
```

The publisher also supports:

```text
mood-boost
```

`status` reports:

```text
role
world
selectedOma
connectedOma
ble
updater
worldState
worldPeers
pendingInteractions
version
```

Add `--no-updates` to either `run` command for an isolated local test.

### Omaway command reference

| Option            | Meaning                                                         |
| ----------------- | --------------------------------------------------------------- |
| `--publisher`     | Create or reopen the writable local world.                      |
| `--world <key>`   | Join as a reader with one canonical z32 world key.              |
| `--oma <id>`      | Require one non-zero 32-character lowercase hexadecimal Oma ID. |
| `--storage <dir>` | Use one persistent data directory. This option is required.     |
| `--no-updates`    | Disable Pear OTA for this run.                                  |
| `--version`, `-v` | Print the Omaway version.                                       |
| `--help`, `-h`    | Show command help.                                              |

`--publisher` and `--world` are mutually exclusive. A reader must supply `--world`.

## Target complete user flow

> [!IMPORTANT]
> This flow is implemented and passes the two-peer software test with mock
> Omas. It has not been verified between two physical Omas because OMA-B was
> unavailable. The current Pear release must not be assumed to provide this
> flow until its `run` interface is verified as described above.

### Connect both Omas

1. Turn on Oma A and Oma B.
2. Start the publisher and reader Omaways.
3. Wait for both terminals to report a connected local Oma.
4. Wait for `worldPeers=1` on each terminal.
5. Confirm that each Oma shows the remote Oma in its peer list.

### Send a greet

1. Press SELECT on the connected home screen.
2. Use UP or LEFT for the previous Oma. Use DOWN or RIGHT for the next Oma.
3. Press SELECT to send `greet`.
4. Oma B shows the incoming request.
5. Press SELECT on Oma B to accept, or press CANCEL to reject.
6. To verify the other result, send a second greet and choose the other action.
7. Both Omas show the selected result.
8. Press CANCEL to dismiss the result.

An accepted `greet` changes both Omas once:

```text
mood += 5
friend_count += 1
energy unchanged
```

A rejected, failed, unavailable, or timed-out `greet` does not change state.

### Apply a world event

Type this in the publisher Omaway terminal:

```text
mood-boost
```

The publisher appends `world.mood_boost` to the world Hypercore. The reader replicates it. Both Omaways deliver it to their local Omas.

Each Oma applies the sequence once:

```text
mood += 10
energy unchanged
friend_count unchanged
```

### Read the result

Omaway reports delivery and route state in its terminal. The Oma screen shows:

- accepted;
- rejected;
- unavailable;
- timeout;
- failed;
- protocol error.

## Oma and Omay

### Reference device profile

| Area          | Reference profile                        |
| ------------- | ---------------------------------------- |
| Processor     | ESP32-S3-WROOM-1-N16R8                   |
| Flash         | 16 MB                                    |
| PSRAM         | 8 MB octal PSRAM                         |
| Display       | ILI9341, 320 × 240 landscape, RGB565     |
| Controls      | UP, DOWN, LEFT, RIGHT, SELECT, CANCEL    |
| Button input  | Active-low TCA9534 at I²C address `0x20` |
| Radio         | Bluetooth LE 5 and Wi-Fi                 |
| Local storage | Two-record NVS state store               |

Firmware permits one BLE central connection. It advertises again after a disconnect.

A port to another embedded computer must provide adapters for display, controls, BLE, storage, and the Omay owner task.

### Local state

Each Oma creates and persists one non-zero 16-byte Oma ID.

```text
oma_id
mood
energy
friend_count
last_world_sequence
recent_interaction_ids
```

Initial values are:

```text
mood = 50
energy = 50
friend_count = 0
last_world_sequence = 0
```

The state store uses two versioned records. It keeps the previous valid record while it writes the next generation. Corrupt or unsupported records fail closed instead of replacing the Oma identity.

### Omay interface

**Omay** is the portable LVGL 9.5.0 user-interface module. Its Night Signal
visual system runs in the macOS SDL simulator and on OMA-A through the ESP-IDF
platform adapter. OMA-A physically passed display, button, BLE, peer-selection,
and greet checks; the two-Oma route remains unverified.

<p align="center">
  <img src="assets/omay-scenes.png" alt="Ten canonical Omay interface scenes" width="100%">
</p>

The ten canonical scenes are:

- home disconnected;
- home connected;
- peer selection;
- outgoing greet;
- incoming greet;
- accepted result;
- rejected result;
- other result;
- world mood boost;
- protocol error.

Omay receives immutable presentation models and emits intents. It does not parse protocol frames, send BLE data, mutate local state, or own platform drivers.

### Physical controls

| Control       | Action                                                          |
| ------------- | --------------------------------------------------------------- |
| UP or LEFT    | Select the previous peer.                                       |
| DOWN or RIGHT | Select the next peer.                                           |
| SELECT        | Open peer selection, send a greet, or accept an incoming greet. |
| CANCEL        | Return, reject a greet, or dismiss a result.                    |

## Protocol

Oma uses wire protocol version 1.

### BLE service

| Purpose              | UUID                                   |
| -------------------- | -------------------------------------- |
| Oma service          | `0308b9cb-d172-5d29-846f-43e3f01a64fe` |
| Omaway command write | `47308375-9f04-557a-bf6e-f6d6c3d2beba` |
| Oma event notify     | `d57af1c2-b4fd-5324-87c3-c3536547ce88` |
| Oma status read      | `33a510d1-eaf4-5a94-89b0-7d04fa189ebb` |

### Message types

```text
HELLO
PRESENCE_UPDATE
PEER_LIST
INTERACTION_REQUEST
INTERACTION_DECISION
INTERACTION_RESULT
WORLD_EVENT
ACK
ERROR
```

### Canonical frame

Each canonical frame includes:

- magic bytes;
- protocol version;
- message type and flags;
- message ID;
- source and destination Oma IDs;
- payload length and payload;
- CRC-32.

A canonical frame is `51..563` bytes.

BLE carries the frame in fixed 20-byte GATT values. Each BLE value has an 8-byte fragment header and up to 12 frame bytes. A logical frame can use at most 48 fragments.

### Timing and bounds

| Rule                        |     Value |
| --------------------------- | --------: |
| BLE fragment reassembly     |  3,000 ms |
| BLE logical ACK             |  3,000 ms |
| BLE retries                 |         2 |
| Pear route ACK              |  5,000 ms |
| Pear route retries          |         1 |
| Greet decision              | 15,000 ms |
| Maximum visible peers       |         8 |
| Oma inbound queue           |  8 frames |
| Oma outbound queue          |  8 frames |
| Omaway pending interactions |        32 |

### Shared vectors

Both codecs use the same files in [`protocol/vectors/`](protocol/vectors/):

- 9 valid binary vectors;
- 9 invalid binary vectors;
- one SHA-256 manifest.

A breaking protocol change requires a new version and a coordinated update to the vectors and both codecs.

### Security limit

Version 1 does not define:

- BLE pairing or bonding;
- a trusted Omaway identity;
- cryptographic Oma identity;
- an Omaway allowlist.

The Oma ID selects an application endpoint. It is not proof of identity. Hyperswarm encrypts the peer stream, but counterpart peers can observe each other's network addresses.

## Directory structure

```text
oma/
├── assets/       README images and diagrams
├── firmware/     ESP-IDF Oma application and board adapters
├── omaway/       Standalone Pear CLI gateway
├── omay/         Portable LVGL interface and SDL simulator
├── protocol/     Shared protocol vectors and message index
├── scripts/      Firmware build helpers
├── sprites/      Oma character source art
└── tests/        Firmware host and device tests
```

| Path        | Purpose                                                           |
| ----------- | ----------------------------------------------------------------- |
| `assets/`   | Contains the README header, diagrams, and Omay scene sheet.       |
| `firmware/` | Contains the native ESP32-S3 application.                         |
| `omaway/`   | Contains the CLI, BLE host, Bare worker, world route, and tests.  |
| `omay/`     | Contains the portable interface, simulator, assets, and evidence. |
| `protocol/` | Contains the shared binary contract vectors.                      |
| `scripts/`  | Contains firmware build helpers.                                  |
| `sprites/`  | Contains the Oma character families and states.                   |
| `tests/`    | Contains firmware host and physical-device tests.                 |

Diagram sources are in [`assets/diagrams/`](assets/diagrams/). Graphviz generates the SVG files that GitHub displays in this README.

## Build from source

### Omaway

Use Node.js 22 or later and npm 10 or later.

```bash
cd omaway
npm ci
npm test
npm run lint
npm run make:darwin-arm64
```

Run the source CLI:

```bash
npm start -- run \
  --publisher \
  --storage "$HOME/.oma/publisher" \
  --no-updates
```

### Omay simulator

Prerequisites:

- LVGL `9.5.0`;
- Apple Clang;
- GNU Make;
- SDL2;
- Python 3;
- Pillow.

```bash
make -C omay/simulator all \
  LVGL_DIR=/path/to/lvgl-9.5.0

make -C omay/simulator test \
  LVGL_DIR=/path/to/lvgl-9.5.0

make -C omay/simulator smoke \
  LVGL_DIR=/path/to/lvgl-9.5.0
```

Run one scene:

```bash
omay/simulator/build/omay-sim \
  --scene incoming-greet \
  --frames 120
```

### Oma firmware

Use ESP-IDF `6.0.2`, LVGL `9.5.0`, and the ESP32-S3 target. Open an ESP-IDF `6.0.2` shell before you run these commands.

From the repository root:

```bash
export OMA_ROOT="$PWD"
export OMAY_DIR="$OMA_ROOT/omay"
export LVGL_DIR=/path/to/lvgl-9.5.0
export OMA_BUILD="$HOME/Library/Caches/oma/build-firmware"
export CCACHE_DIR="$HOME/Library/Caches/oma/ccache"
export IDF_CCACHE_ENABLE=1

idf.py --ccache \
  -C "$OMA_ROOT/firmware" \
  -B "$OMA_BUILD" \
  -D OMAY_DIR="$OMAY_DIR" \
  -D LVGL_DIR="$LVGL_DIR" \
  -D SDKCONFIG="$OMA_BUILD/sdkconfig" \
  -D SDKCONFIG_DEFAULTS="$OMA_ROOT/firmware/sdkconfig.defaults" \
  app
```

The firmware build pins the exact Omay content. A content mismatch is a hard stop. Synchronize the firmware and Omay release; do not bypass the pin.

For a device that already has the expected bootloader and partition table, flash only the application partition:

```bash
export OMA_PORT=/dev/cu.usbserial-<device>

idf.py \
  -C "$OMA_ROOT/firmware" \
  -B "$OMA_BUILD" \
  -p "$OMA_PORT" \
  app-flash monitor
```

Use the CH340/UART USB data position and a data cable. The serial monitor runs at `115200` baud.

> [!CAUTION]
> `app-flash` preserves the bootloader, partition table, NVS identity, and local state.
>
> This repository does not define a safe first-time full-flash procedure for an unprovisioned device. Do not use `erase-flash` as a repair shortcut.

## Tests and verification

### Omaway software

The complete suite passes:

```text
Bare: 196 tests, 1,199 assertions
Node: 28 tests
Lint: pass
Darwin arm64 package build: pass
```

Run it with:

```bash
cd omaway
npm test
npm run lint
npm run make:darwin-arm64
```

The suite starts two real App instances and two real Bare workers on a loopback HyperDHT testnet.

Mock Omas complete one accepted greet, duplicate suppression, one publisher audit block, reader replication, and clean shutdown.

### Oma firmware

The firmware has 19 strict C11 host suites. They cover:

- boot gating;
- shared protocol vectors;
- BLE fragmentation;
- GATT queues and retries;
- message IDs;
- power-safe state;
- peer directory and session tracking;
- display resource cleanup;
- button filtering;
- UI model and intents;
- complete core flows.

Physical OMA-A verification passed with the first production Omay tree:

- boot and advertisement;
- 26-byte status read;
- five-fragment request;
- canonical ACK;
- disconnect and reconnect isolation;
- ILI9341 Omay display;
- all six controls;
- peer list and UI-originated greet;
- logical ACK and unavailable result;
- BLE and UI coexistence;
- no panic, assertion, watchdog, or reboot.

That verified app-only image was 894,032 bytes with 15% application-partition headroom.

The Night Signal Omay tree also compiles in the firmware candidate. The resulting app leaves 14% of the application partition free. Its physical display and control regression has not been recorded.

### Omay

Run:

```bash
make -C omay/simulator test \
  LVGL_DIR=/path/to/lvgl-9.5.0
```

The Night Signal suite includes:

- 26 Python tests;
- strict C11 contract, intent, component, theme, router, lifecycle, and screen tests;
- 16 deterministic sprite arrays;
- 21 visual-spec targets;
- 10 exact 320 × 240 goldens;
- asset and resource limits.

Short-run Night Signal metrics pass:

- 45 maximum objects;
- zero object growth;
- 168-byte heap end delta;
- 0.613 ms maximum scene p95 handler time;
- 7,628 maximum continuously invalidated pixels;
- 7.592 ms maximum input response;
- zero failures.

The earlier production Omay tree passed a 2,279.292-second ten-scene soak. That soak does not prove the later Night Signal binary.

### Verification boundary

These checks are not recorded in the repository evidence:

- one complete route between two physical Omas;
- physical OMA-B acceptance;
- the 30-minute Night Signal SDL and device soaks;
- the Night Signal display, controls, and BLE coexistence on physical hardware;
- deliberate physical NVS-failure injection;
- the complete-flow Omaway build installed from Pear;
- the complete physical route after an Omaway OTA update.

Do not claim those checks from the software route, one-device proof, or SDL evidence.

## Deployment and updates

### Omaway release

Build the standalone binary first:

```bash
cd omaway
npm run make:darwin-arm64
cd ..
```

Create the deployment directory outside the repository:

```bash
pear build \
  --package "$PWD/omaway/package.json" \
  --darwin-arm64-app "$PWD/omaway/out/darwin-arm64/omaway" \
  --target "$PWD/../omaway-deployment" \
  --json
```

Inspect a dry run before staging:

```bash
pear stage --dry-run \
  pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy \
  "$PWD/../omaway-deployment" \
  --json
```

Stage and seed only after release approval:

```bash
pear stage \
  pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy \
  "$PWD/../omaway-deployment" \
  --json

pear seed \
  pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy \
  --no-tty \
  --json
```

Pear OTA then updates the installed Omaway binary:

```text
A maintainer stages a release
  → a seeder serves the release
  → installed Omaway detects it
  → Omaway applies it
  → the user restarts Omaway
```

At least one peer must seed the release. Pear OTA does not update Oma firmware.

## Compatibility and limits

| Layer          | Reference                | Port requirement                                             |
| -------------- | ------------------------ | ------------------------------------------------------------ |
| Oma compute    | ESP32-S3-WROOM-1-N16R8   | Native code, BLE peripheral, storage, display, and controls. |
| Omaway host    | macOS arm64              | Bare, Pear, Apple CoreBluetooth, and persistent storage.     |
| Peer network   | IP network between hosts | Hyperswarm connectivity.                                     |
| User interface | LVGL 9.5.0 at 320 × 240  | Display and input adapters for the target device.            |

Current limits:

- Apple BLE support makes macOS the supported Omaway host;
- the released binary target is `darwin-arm64`;
- a world uses one publisher and one or more readers;
- version 1 displays at most eight remote Omas;
- version 1 provides `greet` and `world.mood_boost` only;
- BLE identity selection is not secure pairing;
- firmware OTA is not included;
- no fixed BLE range is claimed;
- first-time full-device provisioning is not included.

## Troubleshooting

<details>
<summary><strong>The shell cannot find <code>omaway</code></strong></summary>

Run the installed path directly:

```bash
~/.local/bin/omaway --version
```

Add `~/.local/bin` to the shell `PATH` if the command succeeds.

</details>

<details>
<summary><strong>The installed Omaway has no <code>run</code> command</strong></summary>

The Pear release line still contains the earlier gateway build. Build the repository source, or stage the complete-flow package after release approval.

</details>

<details>
<summary><strong>Omaway cannot find an Oma</strong></summary>

Check these items:

1. Bluetooth is enabled.
2. The host granted Bluetooth permission.
3. The Oma is powered on.
4. The Oma advertises service `0308b9cb-d172-5d29-846f-43e3f01a64fe`.
5. The `--oma` value, if present, matches the complete 32-character lowercase Oma ID.

</details>

<details>
<summary><strong>Omaway connects to the wrong Oma</strong></summary>

Stop Omaway. Restart it with the exact ID using the source build:

```bash
./omaway/out/darwin-arm64/omaway run \
  --publisher \
  --storage "$HOME/.oma/publisher" \
  --oma <32-lowercase-hex-oma-id>
```

Oma uses application selection, not BLE bonding. There is no pairing database to reset.

</details>

<details>
<summary><strong>The Omaway peers cannot find each other</strong></summary>

Check these items:

1. Both peers use the same world key.
2. One peer is the publisher and the other is a reader.
3. Both hosts have IP network access.
4. The network permits Hyperswarm traffic.
5. Each peer has one validated local Oma.

</details>

<details>
<summary><strong>The firmware build reports an Omay content mismatch</strong></summary>

The firmware and Omay sources are from different release snapshots. Synchronize the two components and rebuild. Do not remove or bypass the content pin.

</details>

<details>
<summary><strong>An OTA update does not arrive</strong></summary>

Check these items:

1. updates are not disabled with `--no-updates`;
2. the release link is correct;
3. at least one peer is seeding the release;
4. the host has network access.

</details>

## License and acknowledgements

Omaway contains an [Apache License 2.0](omaway/LICENSE) file.

The root repository does not yet apply one finalized license and NOTICE to the firmware, Omay, protocol, assets, and root documentation.

The existing Omaway `NOTICE` still contains placeholder owner and date fields. Do not assume that the Omaway license covers every top-level path.

The character images and generated derivatives were created for Oma. They are project assets.

Oma uses:

- [Pear](https://docs.pears.com/) and Holepunch modules for the gateway runtime and peer network;
- [ESP-IDF](https://github.com/espressif/esp-idf) for the embedded runtime;
- [LVGL](https://lvgl.io/) for the portable embedded interface;
- [Graphviz](https://graphviz.org/) to generate the README diagrams.
