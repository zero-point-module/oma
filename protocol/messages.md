# Oma Protocol Messages

The normative contract is `../docs/wire-contract.md`.

Both owners must implement protocol version `1` exactly.

## Message Numbers

| Value | Name |
|---:|---|
| `0x01` | `HELLO` |
| `0x02` | `PRESENCE_UPDATE` |
| `0x03` | `PEER_LIST` |
| `0x10` | `INTERACTION_REQUEST` |
| `0x11` | `INTERACTION_DECISION` |
| `0x12` | `INTERACTION_RESULT` |
| `0x20` | `WORLD_EVENT` |
| `0x7e` | `ACK` |
| `0x7f` | `ERROR` |

## Required Test Inputs

- `vectors/manifest.json`
- `vectors/valid/*.bin`
- `vectors/invalid/*.bin`

The C and JavaScript codec tests must use the same files.

Do not create separate test-vector implementations for each owner.
