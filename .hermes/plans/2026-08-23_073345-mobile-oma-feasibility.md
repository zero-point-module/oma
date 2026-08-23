# Mobile Oma Compatibility Feasibility and MVP Plan

> **For Hermes:** Use this plan as a bounded implementation guide. Do not change firmware. Stop at each time gate.

**Goal:** Let a phone own a stable OMA identity, join through an omaway gateway, and perform one real interaction with another OMA without making mobile the primary product path.

**Architecture:** The long-term target is a native mobile UI with a small Oma runtime and the same version 1 protocol used by the ESP32 and omaway. For the submission, use a thin mobile web client and a gateway transport adapter only if a 20-minute transport spike succeeds. Keep raw OMA frames unchanged across the gateway boundary.

**Tech Stack:** Existing JavaScript protocol codec and vectors, existing Bare/Pear omaway code, a small responsive web client for the submission path, and Bare Kit or another native shell only after submission.

---

## Decision Summary

### Is it feasible?

Yes, as a staged feature. The shared binary protocol and JavaScript codec make a phone OMA technically practical.

A complete phone-to-gateway-to-ESP path is not a safe four-hour promise from the current repository. The current omaway code has these gaps:

- `omaway/workers/main.js:24-34` uses Hyperswarm for Pear update replication only. It does not join an Oma application network.
- `omaway/workers/main.js:91-103` validates a BLE event source and returns the same frame to the host. This is a loopback proof, not peer routing.
- `omaway/app.js:105-107` emits a route result but does not send it to a destination.
- `omaway/lib/ble-link.js:71-82` can send a frame to an ESP OMA, but production code does not call this method.
- `omaway/lib/ble-link.js:429-435` enables the BLE adapter only on Darwin. The current JavaScript gateway cannot reach an ESP over BLE from Windows.
- There is no mobile application project yet.

The best submission strategy is therefore:

1. Treat mobile as an optional compatibility preview.
2. Prove one phone-to-gateway transport first.
3. Implement only stable identity, connection state, peer presence, and `GREET`.
4. Use a real ESP endpoint only if the gateway host already has a working BLE path.
5. Do not spend submission time on native packaging, app stores, background services, chat, voice, menus, or full P2P routing.

## Recommended Architecture

```text
Phone UI
  |
  | mobile session API
  v
Phone Oma runtime
- stable 16-byte OMA ID
- protocol v1 encode/decode
- connection and interaction state
  |
  | submission: WebSocket adapter
  | later: Bare Kit + Hyperswarm/Protomux
  v
omaway router
- binds one OMA ID to each connection
- validates every frame
- tracks local destinations
  |                         |
  | BLE fragments           | Oma network channel
  v                         v
ESP32 OMA                other omaway gateways
```

### Important design choice

The phone is a logical OMA. It is not a remote control for an ESP32 and it does not emulate an ESP32 BLE peripheral. This keeps phone identity, gateway routing, and ESP identity separate.

### Submission transport

Use a WebSocket connection to one known gateway endpoint. Put the endpoint in a QR code or a short URL. Do not add account creation or service discovery during the four-hour window.

Use binary version 1 OMA frames after registration. The gateway must bind the registered OMA ID to that connection and reject any frame whose `sourceId` differs from the bound ID.

### Long-term transport

Move the phone runtime into a native host with a Bare worker. The existing `isBareKit` handling in `omaway/workers/main.js:8-19` shows that this runtime split was considered, but the repository does not contain an iOS or Android host. This is follow-up work, not submission work.

## Protocol Scope

The version 1 protocol currently supports:

- `HELLO`
- `PRESENCE_UPDATE`
- `PEER_LIST`
- `INTERACTION_REQUEST`
- `INTERACTION_DECISION`
- `INTERACTION_RESULT`
- `WORLD_EVENT`
- `ACK`
- `ERROR`

For the mobile MVP, support only:

1. `HELLO`
2. `PRESENCE_UPDATE`
3. `PEER_LIST`
4. `INTERACTION_REQUEST` with `GREET`
5. `INTERACTION_DECISION`
6. `INTERACTION_RESULT`
7. `ACK` and `ERROR`

Do not describe text chat or voice as working compatibility. Protocol version 1 has no text-message or voice-payload message type.

## Identity and Character Rules

- Create a nonzero random 16-byte OMA ID with the phone crypto API.
- Store it on the phone so the identity survives refresh and restart.
- Show only a short pseudonymous ID in the UI.
- Do not put a real name in the protocol.
- Bind the ID to the active gateway session to prevent simple source spoofing.
- Keep mood and energy local at their existing default values until the gateway sends state.

Protocol version 1 does not carry a display name or character asset. For the MVP, derive the visible character and short label deterministically from the OMA ID. For example, one stable ID bit can select Merle or Tex. This gives every surface the same result without changing the frozen protocol.

A future protocol version can add signed profile metadata. Do not add it now.

## Minimal Mobile UI Scope

Use the existing layout as a visual-state reference, not as a fixed 320 x 240 phone layout.

One responsive portrait screen is enough:

- Character centered in the upper area.
- Gateway connection state near the top.
- Small peer list or peer selector below the character.
- One `GREET` action.
- Incoming request overlay with `ACCEPT` and `DECLINE`.
- Result or error banner.

Reuse these semantics from `design_handoff_oma_screens/README.md`:

- Gold means request or transfer.
- Rose means error.
- Use nearest-neighbor rendering for Merle and Tex.
- Keep the character as the visual center.

Do not implement settings, history, profile editing, voice, menus, multiple navigation levels, or all seven screen compositions.

## Four-Hour Submission Plan

### Gate 1: Prove transport — 0:00 to 0:20

**Objective:** Prove that the target phone can open a connection to a process on the gateway host and exchange one bounded binary payload.

**Actions:**

1. Confirm the gateway host and phone are on a reachable network.
2. Start the smallest available WebSocket endpoint on the actual gateway host.
3. Open a plain phone page and exchange one payload.
4. Confirm whether the endpoint can be hosted beside the current Bare process.

**Stop rule:** If a phone-to-host round trip does not work in 20 minutes, do not investigate several server packages. Keep the mobile item as an architecture and UI preview for submission.

### Gate 2: Prove one valid OMA frame — 0:20 to 1:00

**Objective:** Send and decode one shared version 1 frame without changing its bytes.

**Likely files:**

- Create: `mobile/package.json`
- Create: `mobile/index.html`
- Create: `mobile/src/main.js`
- Create: `mobile/src/session.js`
- Create: `mobile/src/styles.css`
- Modify or wrap: `omaway/lib/protocol-codec.js`
- Test against: `protocol/vectors/valid/hello.bin`

**Actions:**

1. Use a small browser build that can load the existing CommonJS codec and `Buffer`, or add a thin browser adapter.
2. Do not move or rewrite the main codec during the submission window.
3. Generate and persist a phone OMA ID.
4. Encode `HELLO`, send it, decode it at the gateway, and return a valid response.

**Stop rule:** If a shared frame cannot complete a round trip by the one-hour point, do not continue into UI or ESP integration.

### Task 3: Add a bounded mobile session — 1:00 to 1:35

**Objective:** Register one phone OMA and reject source-ID spoofing.

**Likely files:**

- Create: `omaway/lib/mobile-session.js`
- Modify: `omaway/lib/host-protocol.js`
- Modify: `omaway/lib/worker-protocol.js`
- Modify: `omaway/workers/main.js`
- Test: `omaway/test/mobile-session.test.js`

**Required behavior:**

1. Bind one nonzero OMA ID to one mobile connection.
2. Limit messages to the existing 1024-byte IPC limit and 563-byte frame limit.
3. Decode every incoming frame before routing it.
4. Reject a frame if its source ID does not equal the session ID.
5. Remove the session on disconnect.
6. Send `PRESENCE_UPDATE` and a small `PEER_LIST` after registration.

**Do not add:** Accounts, passwords, profile synchronization, database storage, or remote internet exposure.

### Task 4: Route one interaction — 1:35 to 2:25

**Objective:** Complete one `GREET` request and response path.

**Likely files:**

- Create: `omaway/lib/router.js`
- Modify: `omaway/app.js`
- Modify: `omaway/workers/main.js`
- Test: `omaway/test/router.test.js`

**Required behavior:**

1. Route by the 16-byte destination ID.
2. Route phone-to-phone first if two local sessions are available.
3. If a real BLE endpoint is available, route phone-to-ESP with `BleLink.sendFrame()`.
4. Route an ESP event back to the destination phone.
5. Return `DESTINATION_UNAVAILABLE` when the destination is absent.
6. Keep the existing protocol timeouts and ACK rules.

**Hard constraint:** Do not implement cross-gateway Hyperswarm routing in this task unless that route already exists in another active workstream.

### Task 5: Add the minimal phone experience — 2:25 to 3:05

**Objective:** Show the real connection and `GREET` states without a full UI redesign.

**Likely files:**

- Modify: `mobile/src/main.js`
- Modify: `mobile/src/session.js`
- Modify: `mobile/src/styles.css`
- Copy without altering artwork: `design_handoff_oma_screens/assets/merle.png` and `tex.png` into the mobile build assets if the build cannot reference them directly.

**States:**

1. Disconnected
2. Connected and idle
3. Peer available
4. Outgoing `GREET`
5. Incoming request with accept/decline
6. Accepted, rejected, timeout, or error

### Task 6: Verify and capture evidence — 3:05 to 4:00

**Objective:** Produce one reliable submission demonstration.

**Commands:**

- Gateway protocol tests: `cd omaway && npm run test:node`
- Gateway host/worker tests, only if dependencies are ready: `cd omaway && npm run test:bare`
- Mobile unit tests: `cd mobile && npm test`
- Mobile production build: `cd mobile && npm run build`

**Manual smoke:**

1. Open the app on a real phone.
2. Confirm the OMA ID remains stable after refresh.
3. Connect to the gateway.
4. Confirm peer presence.
5. Send one `GREET`.
6. Accept or reject it at the destination.
7. Confirm the result returns to the phone.
8. Disconnect and reconnect once.
9. Record a short video or screenshots while the path is working.

Do not run firmware builds or broad firmware tests for this feature.

## Strategic Follow-Up After Submission

### 1. Implement the actual omaway data plane

**Files likely to change:**

- `omaway/workers/main.js`
- `omaway/lib/router.js`
- `omaway/lib/oma-network.js`
- `omaway/lib/protocol-constants.js` only if the existing `PROTOMUX` constants are incomplete
- `omaway/test/router.test.js`
- `omaway/test/network.test.js`

Use `PROTOMUX.PROTOCOL = "oma/1"`, a world discovery key, bounded sessions, destination routing, duplicate suppression, pending interaction state, ACK tracking, and reconnect handling.

### 2. Extract a portable Oma runtime

Create a shared package that owns:

- protocol constants and codec;
- identity generation and persistence interface;
- message-ID generation;
- connection state;
- pending interactions and timeouts;
- display identity derived from OMA ID.

Keep storage and transport behind small adapters so Bare, browser, iOS, and Android hosts can use the same state machine.

### 3. Build a native mobile host

Use a native shell with a Bare worker if direct Hyperswarm participation is required. Keep UI-to-worker messages bounded and versioned. Add platform lifecycle handling, secure storage, background reconnect behavior, and native build/signing only in this phase.

### 4. Add secure pairing

Use a QR code that carries the gateway endpoint or world key plus a short-lived pairing capability. Bind the phone OMA ID to that capability. Use an encrypted transport before allowing access outside a trusted local demo network.

### 5. Expand protocol and UI only when needed

Text chat, voice, character metadata, history, and profile transfer require explicit product and protocol work. They must not be presented as supported by protocol version 1.

## Main Risks and Mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| Oma application routing is not implemented in `omaway` | Critical | Prove a local route first. Do not promise cross-gateway support for submission. |
| Current JavaScript BLE adapter is Darwin-only | Critical on Windows | Use a Mac gateway with the existing adapter, an already working external BLE bridge, or demonstrate phone-to-phone. Do not build a Windows BLE backend in this four-hour task. |
| Browser cannot use the CommonJS `Buffer` codec directly | Medium | Bundle the existing codec with a Buffer polyfill. Do not rewrite the codec before submission. |
| Local WebSocket access can fail because of LAN, TLS, or mixed-content rules | High | Serve the page and socket from the same host when possible. Prove this in the first 20 minutes. |
| OMA ID can be spoofed without pairing | High outside a demo LAN | Bind source ID to the session now. Add capability-based pairing later. |
| Phone sleep breaks the connection | Medium | Show reconnect state and resend `HELLO`; do not claim reliable background operation. |
| No character metadata exists in protocol v1 | Medium | Derive a stable display character from OMA ID. Do not change the protocol now. |
| Protocol v1 has no text or voice message | Product expectation risk | Limit the demo to presence and `GREET`; describe chat and voice as future work. |
| Native app setup and signing consume the full deadline | High | Use a mobile web client for submission. Move to native after submission. |
| Mobile work interferes with firmware work | High | Keep all mobile files in `mobile/`; do not edit firmware or run firmware builds. |

## Go/No-Go Criteria

Proceed with a live submission addon only if all are true:

- The phone reaches the gateway host in 20 minutes.
- One valid version 1 frame completes a round trip in one hour.
- The work does not require firmware changes.
- The target gateway has a real destination path, or the demo is clearly labeled phone-to-phone.
- There is at least 45 minutes left for real-device verification and evidence capture.

If any criterion fails, submit the mobile layout preview and this technical architecture as planned compatibility work. Protect the primary ESP32 demonstration.