# Product

<!-- impeccable:product-schema 1 -->

## Platform

web

## Stack

The current deliverable is an HTML/CSS/JavaScript design handoff for a mobile app. It is a design reference, not production application code. The eventual native mobile platform and framework are undecided.

## Users

The end-user definition is intentionally early because Oma is being prepared as a hackathon submission. The initial user is a person who has their own character on their phone and wants to try the app and interact through that character.

## Product Purpose

Oma gives each user a character that represents them on a peer-to-peer network. The mobile experience must make that character feel present while it handles messages, voice input, peer interactions, transfers, requests, and failures.

For the hackathon, success means that a reviewer can quickly understand the character-centered experience and see the main Oma network states working as one coherent product.

## Positioning

Oma combines a personal pixel-art character with a peer-to-peer interaction model relayed through an omaway gateway. The character is not decorative branding: it is the visible participant through which the user experiences messages and network activity.

## Operating Context

The experience is used on a phone and demonstrated as part of a hackathon submission. Each user has a character identity. Network activity passes through omaway and follows the protocol shared by the firmware and JavaScript gateway.

## Capabilities and Constraints

- Preserve the seven canonical states from the device handoff: idle, talking, talking overflow, listening, transfer topology, incoming request countdown, and error.
- Preserve creature identities and the peer-to-peer/omaway network model.
- Preserve semantic color meaning: gold for requests and transfer activity; rose for errors.
- The mobile handoff may add history, peer management, and settings.
- The mobile design can use the larger screen and richer interaction model more creatively than the 320 × 240 device display.
- The production mobile platform, framework, and exact feature boundaries remain undecided.

## Brand Commitments

- Product name: Oma.
- User identity is represented by a personal creature character.
- Existing supplied character assets include Merle and Tex in `design_handoff_oma_screens/assets/`.
- Preserve the supplied pixel-character artwork as-is. Do not redraw or reinterpret Merle or Tex; mobile layouts may scale them only with crisp nearest-neighbor rendering.
- The character-centered, nocturnal, networked personality must remain recognizable during the mobile redesign.
- The experience must not feel overly technical or childish.

## Evidence on Hand

- Seven-state HTML design handoff: `design_handoff_oma_screens/Oma UI Explorations.dc.html`.
- Existing handoff specification: `design_handoff_oma_screens/README.md`.
- Character assets: `design_handoff_oma_screens/assets/merle.png` and `design_handoff_oma_screens/assets/tex.png`.
- Shared protocol message definitions and test vectors under `protocol/`.
- No testimonials, market claims, pricing, or production usage evidence is available and none should be invented.

## Product Principles

1. Make the user’s character the visible center of the experience.
2. Make peer-to-peer activity understandable without exposing unnecessary protocol complexity.
3. Preserve clear state semantics across device and mobile surfaces.
4. Use mobile space for continuity, history, and control rather than only enlarging the device screens.
5. Demonstrate real Oma behavior and avoid invented product claims.
