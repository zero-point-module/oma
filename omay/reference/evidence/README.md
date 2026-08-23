# Frozen host-verification evidence

These files are committed summaries of Night Signal V2 host verification. Runtime commands regenerate working reports under ignored `omay/build/reports/`.

- `assets.json` — V2 deterministic image, measured-font, and combined static-resource totals.
- `ui-metrics.json` — V2 all-scene exercised SDL metrics and aggregate ceilings.
- `golden-check.json` — V2 exact hash verification plus ten real simulator recaptures.
- `soak-historical-pre-hardening.json` — historical V1 soak; it does not approve V2.
- `soak.json` — authoritative final V1 soak; it does not approve V2.
- `MANIFEST.sha256` — exact hashes for the committed evidence files.

Night Signal V2 passed the complete no-soak host gate. The user explicitly deferred a new 30-minute V2 soak; it is not claimed as passed.
