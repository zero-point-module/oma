# Frozen host-verification evidence

These files are committed, immutable summaries of host-side Omay verification. Runtime commands also regenerate working reports under ignored `omay/build/reports/`.

- `assets.json` — deterministic image, measured-font, and combined static-resource totals.
- `ui-metrics.json` — all ten exercised SDL scenes and aggregate ceilings.
- `golden-check.json` — exact hash verification plus ten real simulator recaptures.
- `soak-historical-pre-hardening.json` — the successful 2,258-second soak completed before the final disconnected-intent and verification-tool hardening. It is preserved as history but does **not** approve the exact final binary.
- `soak.json` — authoritative exact-final-binary soak: 2,279.292 seconds, ten scenes, every gate passed.
- `MANIFEST.sha256` — exact hashes for the committed evidence files.

The final acceptance claim uses `soak.json`; the historical report remains provenance only.
