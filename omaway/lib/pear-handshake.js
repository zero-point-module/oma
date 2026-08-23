const c = require('compact-encoding')

const PROTOCOL_VERSION = 1
const MAX_VERSION_BYTES = 32
const omaIdEncoding = c.fixed(16)

class HandshakeError extends Error {
  constructor(reason, message) {
    super(message)
    this.name = 'HandshakeError'
    this.reason = reason
  }
}

function encodeHandshake(handshake) {
  return c.encode(handshakeEncoding, handshake)
}

function decodeHandshake(data) {
  if (!Buffer.isBuffer(data)) {
    throw new HandshakeError('MALFORMED_HANDSHAKE', 'handshake must be a buffer')
  }

  const state = { start: 0, end: data.length, buffer: data }
  let handshake
  try {
    handshake = handshakeEncoding.decode(state)
  } catch (error) {
    if (error instanceof HandshakeError) throw error
    throw new HandshakeError('MALFORMED_HANDSHAKE', 'handshake data is malformed')
  }

  if (state.start !== state.end) {
    throw new HandshakeError('TRAILING_HANDSHAKE_DATA', 'handshake has trailing data')
  }

  validateHandshake(handshake)
  return handshake
}

function validateRemoteHandshake(handshake, localWorldKey) {
  validateHandshake(handshake)
  if (!isExactBuffer(localWorldKey, 32)) {
    throw new HandshakeError('INVALID_LOCAL_WORLD_KEY', 'local world key must be 32 bytes')
  }
  if (!handshake.world_key.equals(localWorldKey)) {
    throw new HandshakeError(
      'WORLD_KEY_MISMATCH',
      'remote world key does not match local world key'
    )
  }
  return handshake
}

function validateHandshake(handshake) {
  if (!handshake || handshake.protocol_version !== PROTOCOL_VERSION) {
    throw new HandshakeError('UNSUPPORTED_VERSION', 'handshake protocol version must be 1')
  }
  if (!isExactBuffer(handshake.world_key, 32)) {
    throw new HandshakeError('INVALID_WORLD_KEY', 'world key must be 32 bytes')
  }
  if (
    !isExactBuffer(handshake.connected_oma_id, 16) ||
    handshake.connected_oma_id.every((byte) => byte === 0)
  ) {
    throw new HandshakeError('INVALID_OMA_ID', 'connected Oma id must be 16 nonzero bytes')
  }
  if (
    typeof handshake.omaway_version !== 'string' ||
    Buffer.byteLength(handshake.omaway_version) > MAX_VERSION_BYTES
  ) {
    throw new HandshakeError(
      'INVALID_OMAWAY_VERSION',
      'Omaway version must be a UTF-8 string of at most 32 bytes'
    )
  }
  if (typeof handshake.publisher !== 'boolean') {
    throw new HandshakeError('INVALID_PUBLISHER', 'publisher must be a Boolean')
  }
  return handshake
}

function isExactBuffer(value, length) {
  return Buffer.isBuffer(value) && value.length === length
}

const handshakeEncoding = {
  preencode(state, handshake) {
    validateHandshake(handshake)
    c.uint.preencode(state, handshake.protocol_version)
    c.fixed32.preencode(state, handshake.world_key)
    omaIdEncoding.preencode(state, handshake.connected_oma_id)
    c.string.preencode(state, handshake.omaway_version)
    c.bool.preencode(state, handshake.publisher)
  },
  encode(state, handshake) {
    c.uint.encode(state, handshake.protocol_version)
    c.fixed32.encode(state, handshake.world_key)
    omaIdEncoding.encode(state, handshake.connected_oma_id)
    c.string.encode(state, handshake.omaway_version)
    c.bool.encode(state, handshake.publisher)
  },
  decode(state) {
    const handshake = {
      protocol_version: c.uint.decode(state),
      world_key: c.fixed32.decode(state),
      connected_oma_id: omaIdEncoding.decode(state),
      omaway_version: c.string.decode(state),
      publisher: c.bool.decode(state)
    }
    validateHandshake(handshake)
    return handshake
  }
}

module.exports = {
  HandshakeError,
  decodeHandshake,
  encodeHandshake,
  handshakeEncoding,
  validateRemoteHandshake
}
