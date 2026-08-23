# Corrected 320×240 scene matrix

These raw RGBA targets are design inputs, not LVGL output and not implementation goldens. All identity labels are local profile mappings or bounded Oma IDs. Inputs are six physical keys; SELECT and CANCEL are always named explicitly.

| Scene | Reference | Coverage | Physical action |
|---|---|---|---|
| `home-disconnected` | `home-disconnected.png` | zero-min-max | none |
| `home-disconnected` | `home-disconnected-missing-profile.png` | missing-profile | none |
| `home-connected` | `home-connected.png` | available-peer | select |
| `home-connected` | `home-connected-zero-peers.png` | zero-peers | none |
| `peer-select` | `peer-select.png` | one-peer | select-cancel |
| `peer-select` | `peer-select-max-collision.png` | max-eight collision-expanded | select-cancel |
| `outgoing-pending` | `outgoing-pending.png` | countdown-15 | none |
| `outgoing-pending` | `outgoing-pending-zero.png` | countdown-zero missing-profile | none |
| `incoming-greet` | `incoming-greet-select-focus.png` | countdown-15 select-focus | select-cancel |
| `incoming-greet` | `incoming-greet-cancel-pressed.png` | countdown-zero cancel-pressed | select-cancel |
| `result-accepted` | `result-accepted.png` | known-profile | dismiss |
| `result-accepted` | `result-accepted-collision-id.png` | collision-expanded ID | dismiss |
| `result-rejected` | `result-rejected.png` | no-state-change | dismiss |
| `result-rejected` | `result-rejected-missing-profile.png` | missing-profile | dismiss |
| `result-other` | `result-other-timeout.png` | minimum timeout | dismiss |
| `result-other` | `result-other-failed.png` | unavailable/failed coverage | dismiss |
| `world-mood-boost` | `world-mood-boost.png` | mood-max-clamp | dismiss |
| `world-mood-boost` | `world-mood-boost-interrupted.png` | interruption static-fallback | dismiss |
| `protocol-error` | `protocol-error-min.png` | minimum-code | dismiss |
| `protocol-error` | `protocol-error-max-gap.png` | maximum-code sequence-gap | dismiss |
| `protocol-error` | `protocol-error-unknown.png` | unknown-code | dismiss |
