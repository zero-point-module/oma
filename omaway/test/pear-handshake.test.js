const { test } = require('brittle')
const c = require('compact-encoding')

const {
  HandshakeError,
  decodeHandshake,
  encodeHandshake,
  handshakeEncoding,
  validateRemoteHandshake
} = require('../lib/pear-handshake')

const worldKey = Buffer.alloc(32, 0x11)
const omaId = Buffer.alloc(16, 0x22)

function validHandshake(overrides = {}) {
  return {
    protocol_version: 1,
    world_key: worldKey,
    connected_oma_id: omaId,
    omaway_version: '0.1.1',
    publisher: false,
    ...overrides
  }
}

function expectRejected(t, operation, reason) {
  try {
    operation()
    t.fail(`${reason} was accepted`)
  } catch (error) {
    t.ok(error instanceof HandshakeError, `${reason} returns HandshakeError`)
    t.is(error.reason, reason)
  }
}

test('handshake encodes and decodes fields in contract order', (t) => {
  const publisher = validHandshake({ publisher: true })
  const reader = validHandshake({ publisher: false })

  t.alike(encodeHandshake(publisher), encodeContractOrder(publisher))
  t.alike(decodeHandshake(encodeHandshake(publisher)), publisher)
  t.alike(decodeHandshake(encodeHandshake(reader)), reader)
})

test('handshake exports the direct Protomux compact encoding', (t) => {
  const handshake = validHandshake({ publisher: true })
  const encoded = c.encode(handshakeEncoding, handshake)

  t.alike(encoded, encodeContractOrder(handshake))
  t.alike(c.decode(handshakeEncoding, encoded), handshake)
})

test('handshake rejects protocol versions other than 1', (t) => {
  for (const protocol_version of [0, 2, -1, 1.5]) {
    expectRejected(
      t,
      () => encodeHandshake(validHandshake({ protocol_version })),
      'UNSUPPORTED_VERSION'
    )
  }
})

test('handshake requires exact fixed-size keys and a nonzero Oma id', (t) => {
  for (const world_key of [Buffer.alloc(31), Buffer.alloc(33), new Uint8Array(32)]) {
    expectRejected(t, () => encodeHandshake(validHandshake({ world_key })), 'INVALID_WORLD_KEY')
  }
  for (const connected_oma_id of [Buffer.alloc(15), Buffer.alloc(17), Buffer.alloc(16)]) {
    expectRejected(t, () => encodeHandshake(validHandshake({ connected_oma_id })), 'INVALID_OMA_ID')
  }
})

test('handshake version limit counts UTF-8 bytes', (t) => {
  const exact = 'é'.repeat(16)
  t.is(Buffer.byteLength(exact), 32)
  t.alike(
    decodeHandshake(encodeHandshake(validHandshake({ omaway_version: exact }))).omaway_version,
    exact
  )

  const tooLong = `${exact}a`
  t.is(Buffer.byteLength(tooLong), 33)
  expectRejected(
    t,
    () => encodeHandshake(validHandshake({ omaway_version: tooLong })),
    'INVALID_OMAWAY_VERSION'
  )
})

test('handshake requires a Boolean publisher value', (t) => {
  for (const publisher of [0, 1, 'false', null, undefined]) {
    expectRejected(t, () => encodeHandshake(validHandshake({ publisher })), 'INVALID_PUBLISHER')
  }
})

test('remote handshake must match the configured local world key', (t) => {
  t.alike(validateRemoteHandshake(validHandshake(), worldKey), validHandshake())
  expectRejected(
    t,
    () => validateRemoteHandshake(validHandshake(), Buffer.alloc(32, 0x33)),
    'WORLD_KEY_MISMATCH'
  )
  expectRejected(
    t,
    () => validateRemoteHandshake(validHandshake(), Buffer.alloc(31)),
    'INVALID_LOCAL_WORLD_KEY'
  )
})

test('decode rejects malformed and trailing handshake data', (t) => {
  const encoded = encodeHandshake(validHandshake())
  expectRejected(t, () => decodeHandshake(encoded.subarray(0, -1)), 'MALFORMED_HANDSHAKE')
  expectRejected(
    t,
    () => decodeHandshake(Buffer.concat([encoded, Buffer.from([0])])),
    'TRAILING_HANDSHAKE_DATA'
  )
  expectRejected(t, () => decodeHandshake('not bytes'), 'MALFORMED_HANDSHAKE')
})

function encodeContractOrder(handshake) {
  const omaIdEncoding = c.fixed(16)
  const state = c.state()
  c.uint.preencode(state, handshake.protocol_version)
  c.fixed32.preencode(state, handshake.world_key)
  omaIdEncoding.preencode(state, handshake.connected_oma_id)
  c.string.preencode(state, handshake.omaway_version)
  c.bool.preencode(state, handshake.publisher)
  state.buffer = Buffer.allocUnsafe(state.end)
  c.uint.encode(state, handshake.protocol_version)
  c.fixed32.encode(state, handshake.world_key)
  omaIdEncoding.encode(state, handshake.connected_oma_id)
  c.string.encode(state, handshake.omaway_version)
  c.bool.encode(state, handshake.publisher)
  return state.buffer
}
