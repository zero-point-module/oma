# Omay “Night Signal” Visual V2 Implementation Plan

> **For Hermes:** Use subagent-driven-development to implement this plan task-by-task after explicit user approval. Load `tactile-product-experience`, `pear-solana-badge`, `test-driven-development`, and `requesting-code-review` before implementation.

**Goal:** Transform Omay from a stable but generic embedded interface into a distinctive, character-led 320×240 “Night Signal” experience without changing its public C contract, domain behavior, protocol, or platform boundary.

**Architecture:** Preserve the verified model/router/lifecycle layer and redesign only the private theme, visual components, scene composition, optional localized motion, reference specifications, and implementation goldens. Prove one coherent visual direction in three tracer scenes before touching the remaining scene families. Static composition carries the experience; motion remains small, interruptible, and optional.

**Tech Stack:** Portable C11, LVGL 9.5.0, fixed 320×240 RGB565, Apple Clang, SDL2 simulator, Python 3.9 + existing Pillow, deterministic I8 character sprites, pytest, strict C tests.

---

## 1. Ownership and Working Agreement

Hermes owns the visual direction and should present one strong proposal, not ask the user to assemble a design from weak options. Hermes is not capped by the existing screen compositions or component vocabulary: if a new presentation idea materially improves delight, recognition, or clarity, propose it with evidence. Additions that derive solely from existing authoritative model fields may enter the visual tracer package. Any idea that needs new domain state, wire behavior, persistence, hardware, or public API changes must stop at a mini-RFC until the user explicitly approves that scope.

The user receives two high-value decisions only:

1. **Concept gate:** approve or revise the three native-scale Night Signal tracer references.
2. **LVGL gate:** approve or revise the same three scenes rendered by the actual simulator.

The current implementation remains the engineering baseline, not the visual target.

Non-negotiable workflow rules:

- Do not install or download tools, fonts, or assets without explicit approval.
- Do not generate new character art. Reuse the four deterministic `idle1` profiles.
- Do not change `oma_ui_*` public models, intents, lifecycle, wire semantics, Omaway, or firmware.
- Do not commit, push, merge, or create commit-dependent worktrees without explicit user approval and an exact proposed commit body.
- Preserve current visual evidence before replacing goldens.
- Do not expand all ten screens until the tracer direction is approved at native 1×.
- A technically passing screenshot is not an aesthetic pass.

## 2. Verified Baseline

Current engineering evidence:

- Complete host suite passes.
- Ten-screen router and 10,000-update lifecycle gate pass.
- 2,258.365-second ten-scene soak passes.
- Maximum objects: 71 / 160.
- Object growth: 0.
- Heap end delta: 168 / 1,024 bytes.
- Handler p95: 1.571 / 16 ms.
- Continuous invalidation: 7,384 / 7,680 pixels.
- Continuous full-screen redraws: 0.
- Input response: 2.309 / 100 ms.
- Static resources: 154,444 / 1,048,576 bytes.
- Static headroom: 894,132 bytes.

Implication: animation breadth is constrained, especially in the peer selector, but static layout, typography, depth, larger staging, scene-specific primitives, and modest static resources have substantial room.

## 3. Visual North Star: Night Signal

Omay is a magical pocket radio inhabited by small companions. A greet is a visible signal that travels through a nocturnal world. Each scene is a stage, not a dashboard.

### 3.1 Product principles

1. **Character first:** the active Oma is the visual anchor, not an accessory beside a panel.
2. **Stage, not card grid:** at most one raised prop per scene; never enclose the whole experience in generic rectangles.
3. **One focal event:** each scene answers “what is happening now?” within three seconds.
4. **Physical controls belong to the object:** SELECT/CANCEL legends attach visually to the decision, not to a generic footer rail.
5. **Static richness before motion:** lighting, overlap, scale, rhythm, and silhouette must work in a still frame.
6. **Motion explains cause:** only press, selection, signal progress, reveal, success, or interruption may move.
7. **Device-native:** every decision is reviewed at raw 320×240 and RGB565-safe contrast.

### 3.2 Geometry

Use a 4-pixel micro-grid and 8-pixel composition grid.

```text
Canvas                 320 × 240
Outer safe inset        8 px
Primary alignment      12 px
Compact header          y=8..28
Stage                    y=30..207
Physical key zone        y=210..236
Primary hero             96 or 128 px
Interaction portraits    64 px
Minimum focus edge       2 px
Pressed translation      2 px
```

Empty space is allowed only when it frames a focal actor, signal, or decision. It must not result from deleting content without recomposing the remaining elements.

### 3.3 Depth system

Use four explicit levels:

| Level | Purpose | Treatment |
|---|---|---|
| Base | Night field | `VOID`/`NIGHT`, sparse static stars, no border |
| Stage | Actor/environment | No enclosing card; overlap and local light establish grouping |
| Raised prop | Bubble, selector, signal dial | One per scene; 2 px offset shadow or one selective edge |
| Active/Urgent | Focus, acceptance, protocol fault | Gold fill for action; rose tear/edge for urgent state |

Do not give every region a border. Borders mean focus, boundary, or fault.

### 3.4 Typography hierarchy

Use bundled fonts only unless a later review proves typography is the sole blocker.

Proposed hierarchy:

- Display title: measured Montserrat 20 if it can replace Montserrat 14 while keeping the font allocation ≤65,536 bytes.
- Scene/decision title: Montserrat 16.
- Primary value/countdown: Montserrat 16.
- Body/action: Montserrat 12.
- ID/meta: Omay fallback + Montserrat 12 or Montserrat 10.

Use mixed case for narrative titles where it improves warmth. Reserve uppercase for connection status, exact protocol names/codes, and physical key labels.

Before enabling Montserrat 20, measure its linked section. If replacing Montserrat 14 would exceed the font ceiling or degrade the 1× result, retain 16 as the display maximum. No budget is silently relaxed.

### 3.5 Physical controls

Replace web-style CTA bars with compact key legends:

```text
[ SELECT ] Greet       [ CANCEL ] Back
[ SELECT ] Accept      [ CANCEL ] Reject
                         [ CANCEL ] Dismiss
```

The physical key name remains explicit because the badge is labeled SELECT and CANCEL. The action may use a concise word or existing symbol. A pressed key moves down 2 px and loses its offset shadow within 100 ms.

Single-action scenes place a compact legend at the bottom-right. Only the incoming two-way decision uses a balanced split control composition.

### 3.6 Scene compositions

| Scene family | Night Signal composition |
|---|---|
| Home disconnected | 128 px local Oma staged low-left; identity tucked into header; three stat constellations orbit to the right without a large card; disconnected state is a dim broken signal above the stage |
| Home connected | Same spatial identity for continuity; gold signal beacon/tether activates; compact SELECT legend attaches to the beacon rather than spanning the footer |
| Peer select | Selected peer is the focal 64 px portrait; a three-row viewport shows nearby peers, position, ID, and presence; up/down changes the staged peer; all eight remain reachable |
| Outgoing pending | Local and remote Omas face across a thin gold signal thread; countdown is the central signal node; progress lives in the thread, not a generic horizontal bar |
| Incoming greet | “High-noon” encounter: local and remote portraits face one another; central countdown node; SELECT and CANCEL anchor opposite sides of the decision |
| Accepted result | Participant emerges from a bright bubble/halo; heart and friends deltas become compact positive tokens; no generic result card |
| Rejected result | Bubble collapses/mutes; participant remains identifiable; “no change” is secondary, not the visual focal point |
| Other result | Signal drops or fades; exact timeout/unavailable/failed state dominates; unknown participant remains honest |
| World mood boost | Large local Oma inside a layered moon beam; mood delta appears as a brief raised token; beam bands create depth without full-screen animation |
| Protocol error | Rose vertical tear/fault column crosses the stage; exact name and code sit beside it; one compact CANCEL legend; no duplicated dismiss instruction |

A scene should remain recognizable if its title is temporarily hidden during review.

### 3.7 Signature experience proposals

These are deliberately beyond the current UI and belong in the tracer exploration, not silently in production.

#### A. Oma Signal Sigil — recommended signature twist

Derive a tiny constellation-like visual fingerprint from the existing 16-byte Oma ID. The same ID always yields the same bounded arrangement of points and connecting strokes. Use it beside the local identity on Home and for the selected/active remote participant.

Purpose:

- gives each Oma a memorable visual identity without inventing a remote name;
- reinforces the Night Signal world;
- helps users distinguish peers whose compact IDs are visually similar;
- costs no network bytes, persistent state, or downloaded art.

Safety rules:

- label it as decorative identity, never a security/authentication proof;
- preserve the exact compact ID beside it;
- use at most one local and one remote sigil per scene;
- render inside a maximum 24×24 dirty region;
- derive only from the already copied ID bytes;
- collision-expanded IDs remain the authoritative visible disambiguator.

Prototype implementation choices, in preference order:

1. a handful of bounded LVGL point/line primitives;
2. a 24×24 static local canvas only if measured memory and portability pass;
3. reject the idea if either approach harms legibility or object/invalidation budgets.

#### B. Mood Weather — recommended localized atmosphere

Let the existing authoritative mood and energy values influence a small static aura around the local character:

- mood controls warmth/brightness within the current palette;
- energy controls one to three bounded rays or sparks;
- exact numeric values remain visible;
- updates occur only when model values change;
- the effect remains inside a measured local region and has no ambient loop.

This makes stats feel embodied rather than merely listed. Reject it if the effect reads as an extra meter, competes with the character, or exceeds the invalidation ceiling.

#### C. Mini-RFC lane for larger ideas

If exploration reveals a genuinely better addition that requires new state—examples might include a remembered encounter, a user-selectable visual profile, or a new interaction ritual—write a one-page proposal containing:

- user benefit;
- exact new state and owner;
- public/wire/firmware impact;
- memory and redraw estimate;
- failure and adversarial behavior;
- smallest reversible experiment.

Do not alter code or contracts until the user explicitly approves the mini-RFC.

## 4. Aesthetic Acceptance Contract

Each tracer and final scene must pass all of these at native 320×240:

- Primary event and required action are understandable within three seconds.
- The character, signal, or fault—not a generic panel—is the dominant shape.
- No accidental dead zone exists; negative space visibly frames the focal point.
- No more than one large raised surface appears.
- Controls read as physical-key guidance, not touch buttons.
- Critical text remains legible without zoom.
- The screen has a distinct silhouette from at least two other scene families.
- Unknown profiles and IDs remain honest and do not reuse stale art.
- Color is not the only indicator of focus, availability, or error.
- 1× and nearest-neighbor 2× reviews have no clipping, collision, weak focus, or malformed sprite/glyph edges.

Use a 12-point visual rubric, scored 0–2 each:

1. hierarchy;
2. spacing/rhythm;
3. character integration;
4. control integration;
5. scene identity;
6. native-scale legibility.

A scene needs at least 10/12 and no zero. This is a human review gate, not a machine proxy.

## 5. Technical Acceptance Contract

The redesign must preserve:

- portable C11 and LVGL-public-only shared source;
- all public models, scenes, keys, intents, sanitization, and copied participant semantics;
- exact ID collision behavior;
- offline-peer action suppression;
- object maximum ≤160;
- zero end and transient object growth;
- heap end growth ≤1,024 bytes;
- handler p95 ≤16 ms on the current host;
- input response ≤100 ms;
- continuous invalidation ≤7,680 pixels;
- zero post-warm-up continuous full-screen redraws;
- zero missed intents, assertions, or process failures;
- static resources ≤1,048,576 bytes.

Because this is a substantial object/layout rewrite, the final frozen V2 binary requires a fresh uninterrupted 30-minute soak. The prior presentation-only waiver does not apply.

## 6. Expected File Surface

### Create

- `omay/reference/visual-v1/README.md`
- `omay/reference/visual-v1/all-scenes-1x.png`
- `omay/reference/visual-v1/all-scenes-2x.png`
- `omay/reference/visual-v1/MANIFEST.sha256`
- `omay/reference/visual-v2/DIRECTION.md`
- `omay/reference/visual-v2/tokens.json`
- `omay/reference/visual-v2/scene-matrix.md`
- `omay/reference/visual-v2/screens/*.png`
- `omay/reference/visual-v2/dimensions/*.png`
- `omay/reference/visual-v2/contact-sheet-1x.png`
- `omay/reference/visual-v2/contact-sheet-2x.png`
- `omay/reference/visual-v2/MANIFEST.sha256`
- `omay/tools/render_visual_v2.py`
- `omay/tests/test_visual_v2.py`
- `omay/src/oma_ui_scene_primitives.c` only if two or more approved tracer scenes share an actual primitive

### Modify

- `omay/config/lv_conf.h`
- `omay/include/oma_ui_theme.h`
- `omay/src/internal/oma_ui_internal.h`
- `omay/src/oma_ui_theme.c`
- `omay/src/oma_ui_components.c`
- `omay/src/screens/oma_screen_home.c`
- `omay/src/screens/oma_screen_peer_select.c`
- `omay/src/screens/oma_screen_outgoing.c`
- `omay/src/screens/oma_screen_incoming.c`
- `omay/src/screens/oma_screen_result.c`
- `omay/src/screens/oma_screen_world_event.c`
- `omay/src/screens/oma_screen_error.c`
- `omay/tests/test_ui_theme.c`
- `omay/tests/test_ui_components.c`
- `omay/tests/test_screen_home_peer.c`
- `omay/tests/test_screen_interaction.c`
- `omay/tests/test_screen_results_events.c`
- `omay/tests/test_sim_capture.py`
- `omay/tools/verify_visual_spec.py`
- `omay/tests/test_visual_spec.py`
- `omay/simulator/Makefile`
- `omay/README.md`
- `omay/INTEGRATION.md`
- `omay/reference/resource-budgets.md`
- `omay/tests/golden/*.png` only after V2 is visually approved

Do not create a generalized component merely because two screens both contain rectangles. Share only approved semantics such as key legends, profile presentation, signal nodes, and bounded focus.

---

## Task 0: Preserve the Stable Visual Baseline

**Objective:** Preserve the complete V1 visual evidence before any production rendering changes.

**Files:**

- Create: `omay/reference/visual-v1/README.md`
- Create: `omay/reference/visual-v1/all-scenes-1x.png`
- Create: `omay/reference/visual-v1/all-scenes-2x.png`
- Create: `omay/reference/visual-v1/MANIFEST.sha256`

**Step 1:** Verify the current ten golden hashes and `build/reports/{assets,ui-metrics,soak}.json` pass.

Run:

```bash
(cd omay/tests/golden && shasum -a 256 -c MANIFEST.sha256)
python3 - <<'PY'
import json
from pathlib import Path
for name in ('assets', 'ui-metrics', 'soak'):
    data = json.loads(Path(f'omay/build/reports/{name}.json').read_text())
    assert data['pass'] is True, name
print('baseline reports: PASS')
PY
```

Expected: all ten goldens OK and `baseline reports: PASS`.

**Step 2:** Copy only the two reviewed contact sheets into `reference/visual-v1/`, write a concise status note, and hash them.

**Step 3:** Run a text scan proving no deleted source-artifact terminology has been reintroduced.

**Step 4:** Stop if baseline evidence is not reproducible. Do not redesign on top of an ambiguous state.

**Checkpoint:** No commit. Show the new baseline record and exact diff to the user only if requested.

## Task 1: Build the Night Signal Tracer Reference Package

**Objective:** Prove the direction visually before production C changes.

**Files:**

- Create: `omay/reference/visual-v2/DIRECTION.md`
- Create: `omay/reference/visual-v2/tokens.json`
- Create: `omay/reference/visual-v2/scene-matrix.md`
- Create: `omay/tools/render_visual_v2.py`
- Create: `omay/tests/test_visual_v2.py`
- Generate: three tracer screens and dimension sheets

**Step 1: Write the RED test.**

Require:

- exactly `home-connected`, `incoming-greet`, and `protocol-error` tracer PNGs;
- each image is RGBA 320×240;
- matching dimension sheet for each tracer;
- required spacing/depth/control tokens;
- deterministic hashes;
- 1× and 2× contact sheets.

Run:

```bash
python3 -m pytest -q omay/tests/test_visual_v2.py
```

Expected: FAIL because the package is absent.

**Step 2: Author one coherent direction.**

Use existing sprites and Pillow primitives only. Do not create alternate character art. Do not create three unrelated themes; all tracer screens must look like one product.

Include the Signal Sigil and Mood Weather in the reference exploration. Hermes decides whether each materially improves the composition and documents the verdict. If either weakens clarity, omit it and explain why; innovation is not a quota.

**Step 3:** Generate the three tracer references, dimensions, and contact sheets.

**Step 4:** Inspect at native 1× and nearest-neighbor 2×. Score each with the 12-point rubric.

**Step 5:** Run the V2 test and hash verifier.

Expected: PASS.

### Gate V2-A — concept decision

Present the three tracer screens together, the design rationale in five bullets, resource estimate, and rubric scores. Ask only:

> Approve Night Signal for actual LVGL tracers, or revise the direction?

Do not modify production C before approval.

## Task 2: Establish the V2 Theme and Type Hierarchy

**Objective:** Encode spacing, depth, color, and measured font hierarchy without changing scene behavior.

**Files:**

- Modify: `omay/include/oma_ui_theme.h`
- Modify: `omay/src/oma_ui_theme.c`
- Modify: `omay/config/lv_conf.h` only if the measured font swap passes
- Modify: `omay/tests/test_ui_theme.c`
- Modify: `omay/reference/resource-budgets.md`

**Step 1: Write failing token tests.**

Require 4/8/12 spacing, stage bounds, four depth colors, compact-control heights, and two-pixel focus/offset depth.

Example declarations:

```c
#define OMA_UI_SPACE_MICRO 4
#define OMA_UI_SPACE_BASE 8
#define OMA_UI_SAFE_INSET 8
#define OMA_UI_STAGE_TOP 30
#define OMA_UI_STAGE_BOTTOM 207
#define OMA_UI_KEY_ZONE_TOP 210
```

**Step 2:** Run `make -C omay/simulator theme-test`; expected FAIL on missing V2 tokens.

**Step 3:** Add the minimum tokens and root/stage styling.

**Step 4: Measure, do not assume, the type swap.**

Compile Montserrat 20 and calculate:

```text
current font total - Montserrat 14 + Montserrat 20
```

Use Montserrat 20 only if the total remains ≤65,536 bytes and a native-scale title is materially better. Otherwise keep 16.

**Step 5:** Run theme, component, asset, and full Python tests.

**Step 6:** Update the machine-readable asset report and resource record with measured bytes.

## Task 3: Replace CTA Buttons with Physical Key Legends

**Objective:** Make controls feel native to the badge and reusable across scenes.

**Files:**

- Modify: `omay/src/oma_ui_components.c`
- Modify: `omay/src/internal/oma_ui_internal.h`
- Modify: `omay/tests/test_ui_components.c`

**Step 1: Write failing tests** for:

- compact SELECT and CANCEL keycaps;
- explicit physical key name;
- action text or symbol;
- focused and unfocused geometry;
- 2 px pressed translation;
- shadow removal on press;
- hidden legends receiving no pressed transform.

Suggested private API:

```c
lv_obj_t *oma_ui_component_create_key_legend(
    lv_obj_t *parent,
    oma_ui_key_t key,
    const char *action,
    uint32_t accent_hex,
    bool primary);
```

**Step 2:** Run `make -C omay/simulator component-test`; expected FAIL.

**Step 3:** Refactor the current hint implementation into the key legend while retaining exact intent semantics.

**Step 4:** Run component, intent, and simulator capture tests.

**Step 5:** Capture a standalone key-legend fixture at 1× to verify it does not resemble a touch button.

## Task 4: Implement the Home Tracer in LVGL

**Objective:** Prove character-first staging and stat constellations in the real renderer.

**Files:**

- Modify: `omay/src/screens/oma_screen_home.c`
- Modify: `omay/tests/test_screen_home_peer.c`
- Modify: `omay/tests/test_sim_capture.py`

**Step 1: Write RED structural tests.**

Require:

- 128 px hero as the dominant stage object;
- no 152×130 generic stats card;
- compact ID/status placement;
- three icon/value stats;
- no SELECT legend when disconnected or no peer is available;
- compact connected legend when a peer is available;
- unknown profile uses no stale image;
- object count remains bounded.

**Step 2:** Run `make -C omay/simulator home-peer-test`; expected FAIL against V1 geometry.

**Step 3:** Implement the approved Home connected/disconnected composition using the V2 tokens and key legend.

**Step 4:** Run focused tests and capture both fixtures.

**Step 5:** Compare real LVGL output against the approved tracer. Geometry may differ by raster metrics, but hierarchy and silhouette must match.

**Step 6:** Run both Home scenes through `--exercise` metrics. Reject any continuous invalidation increase caused by static decoration.

## Task 5: Implement the Incoming-Greet Tracer

**Objective:** Turn the incoming decision into a staged encounter rather than a centered portrait over a bar.

**Files:**

- Modify: `omay/src/screens/oma_screen_incoming.c`
- Modify: `omay/tests/test_screen_interaction.c`
- Modify: `omay/tests/test_sim_capture.py`

**Step 1: Write RED tests** requiring:

- local and copied remote participants staged on opposite sides when known;
- honest unknown-profile fallback;
- central countdown node and bounded progress/thread;
- SELECT/Accept and CANCEL/Reject legends attached to opposite sides;
- authoritative participant replacement still causes re-entry;
- peer-list churn still cannot replace the copied participant.

**Step 2:** Run focused interaction and router tests; expected structural failure only.

**Step 3:** Implement the approved high-noon composition.

**Step 4:** Verify countdown values 15, 9, 1, and 0 without broad invalidation.

**Step 5:** Capture select-focus, cancel-focus/pressed, known, and unknown variants at 1×.

## Task 6: Implement the Protocol-Error Tracer

**Objective:** Make the exact protocol fault visually urgent without duplicating text or building a generic card.

**Files:**

- Modify: `omay/src/screens/oma_screen_error.c`
- Modify: `omay/tests/test_screen_results_events.c`
- Modify: `omay/tests/test_sim_capture.py`

**Step 1: Write RED tests** requiring:

- one rose fault tear/column;
- exact mapped name and exact `0x%04X` code;
- sequence-gap override;
- one compact CANCEL legend;
- no duplicated `CANCEL / DISMISS` inside the fault content;
- unknown code remains honest.

**Step 2:** Run `make -C omay/simulator results-events-test`; expected visual-structure failure.

**Step 3:** Implement the tracer composition with stage overlap and no enclosing full card.

**Step 4:** Capture minimum, maximum sequence-gap, and unknown error fixtures.

## Task 7: Review the Three Real LVGL Tracers

**Objective:** Prevent a visually weak direction from propagating to seven more screens.

**Files:**

- Update: `omay/reference/visual-v2/DIRECTION.md`
- Generate: real-LVGL tracer contact sheets under `omay/build/screenshots/v2-tracers/`

**Step 1:** Capture Home connected/disconnected, Incoming known/unknown, and Protocol Error at native 1×.

**Step 2:** Produce nearest-neighbor 2× and grayscale silhouette sheets.

**Step 3:** Score every tracer with the 12-point rubric. Require ≥10/12 and no zero.

**Step 4:** Run focused tests, full suite, three-scene metrics, and resource report.

### Gate V2-B — actual renderer decision

Present the real LVGL tracer sheet next to the approved reference. Ask only:

> Approve Night Signal propagation, or revise the tracer system?

Do not modify the remaining screen families before approval.

## Task 8: Rebuild the Peer Selector as a Signal Dial

**Objective:** Keep all eight peers accessible while making the selected peer the visual focus.

**Files:**

- Modify: `omay/src/screens/oma_screen_peer_select.c`
- Modify: `omay/tests/test_screen_home_peer.c`

**Step 1:** Add a pure private viewport helper that returns at most three visible peer indices around `selected_peer`.

**Step 2:** Write tests for selection at indices 0, 1, middle, 6, and 7; zero peers; collisions; offline selected peer; and unknown profile.

**Step 3:** Run the focused test; expected FAIL before helper/composition changes.

**Step 4:** Implement one 64 px selected portrait plus a compact three-row viewport and position indicator.

**Step 5:** Keep focus invalidation bounded. Do not move or redraw the whole 294×160 region for a selection change.

**Step 6:** Run all peer fixtures through metrics. The current 7,384-pixel ceiling leaves only 296 pixels of margin; reduce invalidation rather than consuming more.

## Task 9: Rebuild Outgoing Pending as a Signal Bridge

**Objective:** Make the copied participant and countdown feel like an active connection event.

**Files:**

- Modify: `omay/src/screens/oma_screen_outgoing.c`
- Modify: `omay/tests/test_screen_interaction.c`

**Step 1:** Write structural tests for local/remote staging, unknown remote, central signal node, and absence of generic progress-card geometry.

**Step 2:** Implement the approved bridge with static line segments and a bounded dynamic endpoint/countdown region.

**Step 3:** Verify participant replacement, 15/9/1/0 seconds, and no input intents.

**Step 4:** Run focused metrics and native captures.

## Task 10: Give Each Result a Distinct Silhouette

**Objective:** Stop accepted, rejected, and other results from looking like one card with different text.

**Files:**

- Modify: `omay/src/screens/oma_screen_result.c`
- Modify: `omay/tests/test_screen_results_events.c`

**Step 1:** Write RED tests for three scene-specific structures:

- accepted bright bubble/halo and positive stat tokens;
- rejected muted/collapsed bubble;
- timeout/unavailable/failed broken-signal treatment.

**Step 2:** Preserve exact titles, copied participant identity, unknown handling, and dismiss intent.

**Step 3:** Implement shared participant setup but separate scene composition functions. Do not branch only on colors/text inside one generic card.

**Step 4:** Capture all result variants, including collision ID and missing profile.

## Task 11: Deepen the World Mood-Boost Stage

**Objective:** Turn the current rectangular beam into a layered scene while staying static and cheap.

**Files:**

- Modify: `omay/src/screens/oma_screen_world_event.c`
- Modify: `omay/tests/test_screen_results_events.c`

**Step 1:** Write a RED test for layered beam bands, overlapping 128 px local actor, honest unknown fallback, and one compact dismiss legend.

**Step 2:** Implement three static bands or edges with no ambient loop.

**Step 3:** Keep the mood delta local and high-contrast.

**Step 4:** Run known/unknown fixtures, object count, and screenshot review.

## Task 12: Add Only Purposeful Local Motion

**Objective:** Add life without using animation to hide weak composition.

**Files:**

- Modify only approved screen/component files; create `omay/src/oma_ui_motion.c` only if two or more scenes share identical lifecycle-safe animation behavior
- Modify: `omay/tests/test_ui_lifecycle.c`
- Modify: `omay/tests/test_sim_metrics.py`

Candidate events:

- existing 2 px key press;
- peer-selection shift or focus settle, 120–180 ms, input-triggered;
- one-shot accepted-result emphasis, ≤300 ms, local bounds;
- signal progress endpoint update, no ambient loop.

**Step 1:** Prove the static screens pass the aesthetic gate first.

**Step 2:** Write lifecycle tests for interruption, scene leave, and repeated route changes.

**Step 3:** Add one event at a time and measure its exact invalidated union.

**Step 4:** Remove any motion that breaches a ceiling or fails to explain state/cause/result.

No continuous full-screen animation, blur, runtime scaling, or decorative loop is allowed.

## Task 13: Expand and Freeze the Complete V2 Visual Specification

**Objective:** Turn the approved direction into deterministic references for all required variants.

**Files:**

- Modify: `omay/tools/verify_visual_spec.py`
- Modify: `omay/tests/test_visual_spec.py`
- Update: `omay/reference/visual-v2/scene-matrix.md`
- Generate: all required V2 targets, dimensions, and hashes

**Step 1:** Extend the V2 RED test from three tracers to every existing required variant.

**Step 2:** Generate the full corrected reference package.

**Step 3:** Verify every target is 320×240, deterministic, and semantically distinct.

**Step 4:** Inspect complete 1× and 2× contact sheets. Require rubric pass per scene family.

**Step 5:** Preserve V1 records; do not overwrite historical contact sheets.

## Task 14: Replace Implementation Goldens Only After Approval

**Objective:** Make exact screenshot regression protect the approved V2 rather than the old layout.

**Files:**

- Replace: `omay/tests/golden/*.png`
- Replace: `omay/tests/golden/MANIFEST.sha256`
- Update: `omay/build/reports/screenshot-comparison.json`

**Step 1:** Capture all ten canonical scenes from the actual simulator.

**Step 2:** Conduct final 1× and 2× visual review before copying anything into `tests/golden/`.

**Step 3:** Copy reviewed captures to goldens and regenerate hashes.

**Step 4:** Recapture independently and compare.

Expected:

```text
goldens=10 differences=0
```

## Task 15: Run the Complete Engineering Gates

**Objective:** Prove the visual redesign did not compromise the stable architecture.

**Step 1:** Run the complete suite.

```bash
/usr/bin/time -p make -C omay/simulator test
```

Expected: all Python, strict C, boundary, asset, spec, router, lifecycle, screen, and capture tests pass.

**Step 2:** Run all ten scenes with `--exercise` and regenerate `ui-metrics.json`.

**Step 3:** Regenerate `assets.json` from measured linked sections.

**Step 4:** Verify goldens and manifests.

**Step 5:** Run `git diff --check` and the credential/dangerous-call scan.

**Step 6:** Request two independent read-only reviews:

1. composition/component/lifecycle and intent semantics;
2. assets/specs/capture/metrics/resource/tooling.

Fix every blocker, rerun the complete suite, and recapture if pixels change.

## Task 16: Run the Final Frozen-Binary Soak

**Objective:** Establish UI-E stability on the exact final V2 binary.

**Step 1:** Freeze source and report a deterministic tree snapshot hash.

**Step 2:** Run:

```bash
python3 omay/tools/run_soak.py \
  --duration-seconds 1800 \
  --report omay/build/reports/soak-v2.json
```

The fail-fast runner must abort after any scene segment that breaches a gate.

**Step 3:** Verify on disk:

- duration ≥1,800 seconds;
- all ten scenes present;
- expected intents equal emitted intents;
- zero assertions/failures;
- zero end/transient object growth;
- object maximum ≤160;
- heap growth ≤1,024 bytes;
- zero continuous full-screen redraws;
- handler/input/invalidation ceilings pass;
- report-level `pass` is true.

No source or pixel change occurs after this run without invalidating the V2 soak.

## Task 17: Update Living Documentation and Prepare the Approval Diff

**Objective:** Make the visual system and evidence understandable to firmware integrators and future contributors.

**Files:**

- Modify: `omay/README.md`
- Modify: `omay/INTEGRATION.md`
- Modify: `omay/reference/resource-budgets.md`
- Finalize: `omay/reference/visual-v2/DIRECTION.md`

Document:

- Night Signal principles and geometry;
- depth, type, controls, and motion contracts;
- measured resource use;
- exact final metrics;
- V2 soak evidence;
- device-only UI-F gates still pending;
- preserved V1 baseline location.

Then show the user:

- exact changed-file list;
- final 1×/2× contact sheets;
- test/metrics/soak summary;
- independent review verdicts;
- exact proposed commit title and body;
- attribution rationale.

Do not commit, push, or open a PR until the user explicitly approves those exact side effects.

---

## 7. Parallelization Policy

Before tracer approval, keep one owner for visual direction, tokens, and reference composition.

After Gate V2-B, scene work may be parallelized only if the user authorizes the required branch/commit workflow:

- Worktree A: Home + peer selector;
- Worktree B: outgoing + incoming interactions;
- Worktree C: result + world + error;
- Integrator: theme, shared components, Makefile, goldens, metrics, and review reconciliation.

Shared theme/component files remain integrator-owned. No subagent edits goldens or common registries.

Without commit/worktree approval, execute sequentially in the current tree.

## 8. Risks and Controls

| Risk | Control |
|---|---|
| Visual ambition turns into asset churn | Existing sprites and LVGL primitives first; no new character art |
| Mockup looks good but LVGL cannot reproduce it | Three real-renderer tracer gate before propagation |
| Generic abstractions flatten scene identity | Share semantics only; keep screen composition local |
| Peer selection exceeds redraw ceiling | Three-row viewport, bounded focus, per-step union measurement |
| Larger font breaks budget | Replace, do not merely add; measure linked sections |
| Motion causes lifecycle leaks | Optional, one event at a time, interruption and 10k lifecycle tests |
| Unknown identity becomes decorative fiction | Existing model and stale-art regressions remain mandatory |
| V1 evidence is lost | Preserve contact sheets and hashes before replacement |
| Technical tests are mistaken for design approval | Native-scale rubric and two explicit visual gates |
| Scope leaks into protocol/firmware | Public contract and boundary tests remain frozen |

## 9. Definition of Done

Night Signal V2 is complete only when:

- the user approves the three reference tracers and three real LVGL tracers;
- all ten scenes use the approved visual system;
- every scene family passes the 1× rubric;
- controls feel physical, not touch-like;
- all existing behavior and adversarial regressions remain green;
- ten new implementation goldens compare exactly;
- assets and metrics pass every ceiling;
- two independent reviews report no blockers;
- the exact frozen V2 binary passes the full 30-minute soak;
- documentation and historical V1 evidence are current;
- no commit/push occurs without explicit approval.
