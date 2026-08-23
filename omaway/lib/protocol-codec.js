const {
  ACK_STATUSES,
  CAPACITIES,
  DECISIONS,
  ERROR_CODES,
  FLAGS,
  FRAME,
  INTERACTIONS,
  MESSAGE_TYPES,
  MESSAGE_TYPE_NAMES,
  PRESENCE,
  PROTOCOL_VERSION,
  RESULTS,
  ROLES,
  WORLD_EVENTS
} = require('./protocol-constants')

const reasonWireCodes = Object.freeze({
  UNSUPPORTED_VERSION: ERROR_CODES.UNSUPPORTED_VERSION,
  UNKNOWN_MESSAGE_TYPE: ERROR_CODES.UNKNOWN_MESSAGE_TYPE,
  INVALID_FLAGS: ERROR_CODES.INVALID_FLAGS,
  INVALID_LENGTH: ERROR_CODES.INVALID_LENGTH,
  INVALID_CRC: ERROR_CODES.INVALID_CRC,
  INVALID_SOURCE: ERROR_CODES.INVALID_SOURCE,
  INVALID_DESTINATION: ERROR_CODES.INVALID_DESTINATION,
  MALFORMED_PAYLOAD: ERROR_CODES.MALFORMED_PAYLOAD
})

class ProtocolError extends Error {
  constructor(reason) {
    super(reason)
    this.name = 'ProtocolError'
    this.reason = reason
    this.wireCode = reasonWireCodes[reason] ?? null
  }
}

function decodeFrame(frame) {
  validateFrame(frame)

  const type = frame[3]
  const payloadLength = frame.readUInt16BE(45)
  const payloadBytes = frame.subarray(47, 47 + payloadLength)

  return {
    version: frame[2],
    type,
    typeName: MESSAGE_TYPE_NAMES[type],
    flags: frame[4],
    messageId: frame.subarray(5, 13),
    sourceId: frame.subarray(13, 29),
    destinationId: frame.subarray(29, 45),
    payload: decodePayload(type, payloadBytes)
  }
}

function validateFrame(frame) {
  if (!Buffer.isBuffer(frame) || frame.length < FRAME.MIN_BYTES || frame.length > FRAME.MAX_BYTES) {
    fail('INVALID_LENGTH')
  }

  if (frame[0] !== FRAME.MAGIC_FIRST || frame[1] !== FRAME.MAGIC_SECOND) {
    fail('INVALID_MAGIC')
  }

  if (frame[2] !== PROTOCOL_VERSION) fail('UNSUPPORTED_VERSION')

  const flags = frame[4]
  if ((flags & ~FLAGS.KNOWN_MASK) !== 0) fail('INVALID_FLAGS')

  const type = frame[3]
  if (MESSAGE_TYPE_NAMES[type] === undefined) fail('UNKNOWN_MESSAGE_TYPE')
  validateRequiredFlags(type, flags)

  const payloadLength = frame.readUInt16BE(45)
  const expectedLength = FRAME.HEADER_BYTES + payloadLength + FRAME.CRC_BYTES
  if (payloadLength > FRAME.MAX_PAYLOAD_BYTES || frame.length !== expectedLength) {
    fail('INVALID_LENGTH')
  }

  const storedCrc = frame.readUInt32BE(frame.length - FRAME.CRC_BYTES)
  const computedCrc = crc32(frame.subarray(0, -FRAME.CRC_BYTES))
  if (storedCrc !== computedCrc) fail('INVALID_CRC')

  validateIdentifiers(type, flags, frame)
  validatePayload(type, frame.subarray(47, -FRAME.CRC_BYTES), frame)
}

function validateRequiredFlags(type, flags) {
  const requiredFlags = {
    [MESSAGE_TYPES.INTERACTION_REQUEST]: FLAGS.ACK_REQUIRED,
    [MESSAGE_TYPES.INTERACTION_DECISION]: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
    [MESSAGE_TYPES.INTERACTION_RESULT]: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
    [MESSAGE_TYPES.WORLD_EVENT]: FLAGS.ACK_REQUIRED | FLAGS.BROADCAST,
    [MESSAGE_TYPES.ACK]: FLAGS.RESPONSE,
    [MESSAGE_TYPES.ERROR]: FLAGS.RESPONSE
  }[type]

  if (requiredFlags !== undefined && (flags & requiredFlags) !== requiredFlags) {
    fail('INVALID_FLAGS')
  }
}

function validateIdentifiers(type, flags, frame) {
  const sourceIsGateway = isZero(frame.subarray(13, 29))
  const destinationIsGateway = isZero(frame.subarray(29, 45))
  const isBroadcast = (flags & FLAGS.BROADCAST) !== 0

  if (isBroadcast && !destinationIsGateway) fail('INVALID_DESTINATION')

  const gatewayDestinationAllowed =
    type === MESSAGE_TYPES.HELLO ||
    type === MESSAGE_TYPES.INTERACTION_DECISION ||
    type === MESSAGE_TYPES.ACK ||
    type === MESSAGE_TYPES.ERROR

  if (!isBroadcast && destinationIsGateway && !gatewayDestinationAllowed) {
    fail('INVALID_DESTINATION')
  }

  switch (type) {
    case MESSAGE_TYPES.HELLO:
      if (sourceIsGateway === destinationIsGateway) fail('INVALID_SOURCE')
      break

    case MESSAGE_TYPES.PRESENCE_UPDATE:
    case MESSAGE_TYPES.PEER_LIST:
      if (!sourceIsGateway) fail('INVALID_SOURCE')
      if (destinationIsGateway) fail('INVALID_DESTINATION')
      break

    case MESSAGE_TYPES.INTERACTION_REQUEST:
    case MESSAGE_TYPES.INTERACTION_RESULT:
      if (sourceIsGateway) fail('INVALID_SOURCE')
      if (destinationIsGateway) fail('INVALID_DESTINATION')
      break

    case MESSAGE_TYPES.INTERACTION_DECISION:
      if (sourceIsGateway) fail('INVALID_SOURCE')
      if (!destinationIsGateway) fail('INVALID_DESTINATION')
      break

    case MESSAGE_TYPES.WORLD_EVENT:
      if (!sourceIsGateway) fail('INVALID_SOURCE')
      if (!destinationIsGateway) fail('INVALID_DESTINATION')
      break
  }
}

function validatePayload(type, payload, frame) {
  switch (type) {
    case MESSAGE_TYPES.HELLO:
      requirePayload(
        payload.length === 6 && includesValue(ROLES, payload[0]) && (payload[5] & 0xf0) === 0
      )
      break

    case MESSAGE_TYPES.PRESENCE_UPDATE:
      requirePayload(
        payload.length === 6 &&
          includesValue(PRESENCE, payload[0]) &&
          payload[1] <= 100 &&
          payload[2] <= 100 &&
          payload[5] === 0
      )
      break

    case MESSAGE_TYPES.PEER_LIST:
      validatePeerList(payload)
      break

    case MESSAGE_TYPES.INTERACTION_REQUEST:
      requirePayload(payload.length === 1 && includesValue(INTERACTIONS, payload[0]))
      break

    case MESSAGE_TYPES.INTERACTION_DECISION:
      requirePayload(
        payload.length === 25 &&
          !isZero(payload.subarray(0, 16)) &&
          includesValue(DECISIONS, payload[24])
      )
      break

    case MESSAGE_TYPES.INTERACTION_RESULT:
      requirePayload(
        payload.length === 25 &&
          !isZero(payload.subarray(0, 16)) &&
          includesValue(RESULTS, payload[24])
      )
      break

    case MESSAGE_TYPES.WORLD_EVENT:
      requirePayload(
        payload.length === 9 &&
          frame.subarray(5, 13).equals(payload.subarray(0, 8)) &&
          includesValue(WORLD_EVENTS, payload[8])
      )
      break

    case MESSAGE_TYPES.ACK:
      requirePayload(payload.length === 25 && includesValue(ACK_STATUSES, payload[24]))
      break

    case MESSAGE_TYPES.ERROR:
      validateErrorPayload(payload)
      break
  }
}

function validatePeerList(payload) {
  requirePayload(payload.length >= 1)

  const count = payload[0]
  requirePayload(count <= CAPACITIES.MAX_PEERS && payload.length === 1 + count * 17)

  for (let index = 0; index < count; index++) {
    const offset = 1 + index * 17
    requirePayload(
      !isZero(payload.subarray(offset, offset + 16)) &&
        includesValue(PRESENCE, payload[offset + 16])
    )
  }
}

function validateErrorPayload(payload) {
  requirePayload(payload.length >= 27)

  const detailLength = payload[26]
  const detail = payload.subarray(27)
  requirePayload(
    detailLength <= CAPACITIES.MAX_ERROR_DETAIL_BYTES &&
      payload.length === 27 + detailLength &&
      includesValue(ERROR_CODES, payload.readUInt16BE(24)) &&
      Buffer.from(detail.toString('utf8'), 'utf8').equals(detail)
  )
}

function includesValue(values, value) {
  return Object.values(values).includes(value)
}

function isZero(bytes) {
  for (const byte of bytes) {
    if (byte !== 0) return false
  }

  return true
}

function requirePayload(condition) {
  if (!condition) fail('MALFORMED_PAYLOAD')
}

function fail(reason) {
  throw new ProtocolError(reason)
}

function decodePayload(type, payload) {
  switch (type) {
    case MESSAGE_TYPES.HELLO:
      return {
        role: payload[0],
        firmwareMajor: payload[1],
        firmwareMinor: payload[2],
        firmwarePatch: payload[3],
        stateSchema: payload[4],
        capabilityFlags: payload[5]
      }

    case MESSAGE_TYPES.PRESENCE_UPDATE:
      return {
        presence: payload[0],
        mood: payload[1],
        energy: payload[2],
        friendCount: payload.readUInt16BE(3)
      }

    case MESSAGE_TYPES.PEER_LIST: {
      const peers = []

      for (let index = 0; index < payload[0]; index++) {
        const offset = 1 + index * 17
        peers.push({
          omaId: payload.subarray(offset, offset + 16),
          presence: payload[offset + 16]
        })
      }

      return { peers }
    }

    case MESSAGE_TYPES.INTERACTION_REQUEST:
      return { interactionType: payload[0] }

    case MESSAGE_TYPES.INTERACTION_DECISION:
      return {
        requestSourceId: payload.subarray(0, 16),
        requestMessageId: payload.subarray(16, 24),
        decision: payload[24]
      }

    case MESSAGE_TYPES.INTERACTION_RESULT:
      return {
        requestSourceId: payload.subarray(0, 16),
        requestMessageId: payload.subarray(16, 24),
        result: payload[24]
      }

    case MESSAGE_TYPES.WORLD_EVENT:
      return {
        sequence: payload.readBigUInt64BE(0),
        eventType: payload[8]
      }

    case MESSAGE_TYPES.ACK:
      return {
        acknowledgedSourceId: payload.subarray(0, 16),
        acknowledgedMessageId: payload.subarray(16, 24),
        status: payload[24]
      }

    case MESSAGE_TYPES.ERROR: {
      const detailLength = payload[26]
      return {
        relatedSourceId: payload.subarray(0, 16),
        relatedMessageId: payload.subarray(16, 24),
        errorCode: payload.readUInt16BE(24),
        detail: payload.subarray(27, 27 + detailLength).toString('utf8')
      }
    }

    default:
      throw new TypeError(`Unknown message type: ${type}`)
  }
}

function encodeFrame(message) {
  requireUInt(message?.version ?? PROTOCOL_VERSION, 8)
  requireUInt(message?.type, 8)
  requireUInt(message?.flags, 8)
  if (MESSAGE_TYPE_NAMES[message.type] === undefined) fail('UNKNOWN_MESSAGE_TYPE')
  requireFixedBuffer(message?.messageId, FRAME.MESSAGE_ID_BYTES)
  requireFixedBuffer(message?.sourceId, FRAME.OMA_ID_BYTES)
  requireFixedBuffer(message?.destinationId, FRAME.OMA_ID_BYTES)
  requireObject(message?.payload)
  const payload = encodePayload(message.type, message.payload)
  const frame = Buffer.alloc(FRAME.HEADER_BYTES + payload.length + FRAME.CRC_BYTES)

  frame[0] = FRAME.MAGIC_FIRST
  frame[1] = FRAME.MAGIC_SECOND
  frame[2] = message.version ?? PROTOCOL_VERSION
  frame[3] = message.type
  frame[4] = message.flags
  message.messageId.copy(frame, 5)
  message.sourceId.copy(frame, 13)
  message.destinationId.copy(frame, 29)
  frame.writeUInt16BE(payload.length, 45)
  payload.copy(frame, FRAME.HEADER_BYTES)
  frame.writeUInt32BE(crc32(frame.subarray(0, -FRAME.CRC_BYTES)), frame.length - 4)

  validateFrame(frame)
  return frame
}

function requireFixedBuffer(value, length) {
  if (!Buffer.isBuffer(value) || value.length !== length) fail('MALFORMED_PAYLOAD')
}

function requireObject(value) {
  if (value === null || typeof value !== 'object') fail('MALFORMED_PAYLOAD')
}

function requireUInt(value, bits) {
  const maximum = 2 ** bits - 1
  if (!Number.isInteger(value) || value < 0 || value > maximum) fail('MALFORMED_PAYLOAD')
}

function requireUInt64(value) {
  if (typeof value !== 'bigint' || value < 0n || value > 0xffffffffffffffffn) {
    fail('MALFORMED_PAYLOAD')
  }
}

function encodePayload(type, payload) {
  switch (type) {
    case MESSAGE_TYPES.HELLO:
      requireUInt(payload.role, 8)
      requireUInt(payload.firmwareMajor, 8)
      requireUInt(payload.firmwareMinor, 8)
      requireUInt(payload.firmwarePatch, 8)
      requireUInt(payload.stateSchema, 8)
      requireUInt(payload.capabilityFlags, 8)
      return Buffer.from([
        payload.role,
        payload.firmwareMajor,
        payload.firmwareMinor,
        payload.firmwarePatch,
        payload.stateSchema,
        payload.capabilityFlags
      ])

    case MESSAGE_TYPES.PRESENCE_UPDATE: {
      requireUInt(payload.presence, 8)
      requireUInt(payload.mood, 8)
      requireUInt(payload.energy, 8)
      requireUInt(payload.friendCount, 16)
      const encoded = Buffer.alloc(6)
      encoded[0] = payload.presence
      encoded[1] = payload.mood
      encoded[2] = payload.energy
      encoded.writeUInt16BE(payload.friendCount, 3)
      return encoded
    }

    case MESSAGE_TYPES.PEER_LIST: {
      if (!Array.isArray(payload.peers)) fail('MALFORMED_PAYLOAD')
      if (payload.peers.length > CAPACITIES.MAX_PEERS) fail('MALFORMED_PAYLOAD')
      const encoded = Buffer.alloc(1 + payload.peers.length * 17)
      encoded[0] = payload.peers.length

      for (let index = 0; index < payload.peers.length; index++) {
        const offset = 1 + index * 17
        requireObject(payload.peers[index])
        requireFixedBuffer(payload.peers[index].omaId, FRAME.OMA_ID_BYTES)
        requireUInt(payload.peers[index].presence, 8)
        payload.peers[index].omaId.copy(encoded, offset)
        encoded[offset + 16] = payload.peers[index].presence
      }

      return encoded
    }

    case MESSAGE_TYPES.INTERACTION_REQUEST:
      requireUInt(payload.interactionType, 8)
      return Buffer.from([payload.interactionType])

    case MESSAGE_TYPES.INTERACTION_DECISION:
      return encodeInteractionReference(payload, 'decision')

    case MESSAGE_TYPES.INTERACTION_RESULT:
      return encodeInteractionReference(payload, 'result')

    case MESSAGE_TYPES.WORLD_EVENT: {
      requireUInt64(payload.sequence)
      requireUInt(payload.eventType, 8)
      const encoded = Buffer.alloc(9)
      encoded.writeBigUInt64BE(payload.sequence, 0)
      encoded[8] = payload.eventType
      return encoded
    }

    case MESSAGE_TYPES.ACK: {
      requireFixedBuffer(payload.acknowledgedSourceId, FRAME.OMA_ID_BYTES)
      requireFixedBuffer(payload.acknowledgedMessageId, FRAME.MESSAGE_ID_BYTES)
      requireUInt(payload.status, 8)
      const encoded = Buffer.alloc(25)
      payload.acknowledgedSourceId.copy(encoded, 0)
      payload.acknowledgedMessageId.copy(encoded, 16)
      encoded[24] = payload.status
      return encoded
    }

    case MESSAGE_TYPES.ERROR: {
      requireFixedBuffer(payload.relatedSourceId, FRAME.OMA_ID_BYTES)
      requireFixedBuffer(payload.relatedMessageId, FRAME.MESSAGE_ID_BYTES)
      requireUInt(payload.errorCode, 16)
      if (typeof payload.detail !== 'string') fail('MALFORMED_PAYLOAD')
      const detail = Buffer.from(payload.detail, 'utf8')
      if (detail.length > CAPACITIES.MAX_ERROR_DETAIL_BYTES) fail('MALFORMED_PAYLOAD')
      const encoded = Buffer.alloc(27 + detail.length)
      payload.relatedSourceId.copy(encoded, 0)
      payload.relatedMessageId.copy(encoded, 16)
      encoded.writeUInt16BE(payload.errorCode, 24)
      encoded[26] = detail.length
      detail.copy(encoded, 27)
      return encoded
    }

    default:
      fail('UNKNOWN_MESSAGE_TYPE')
  }
}

function encodeInteractionReference(payload, valueName) {
  requireFixedBuffer(payload.requestSourceId, FRAME.OMA_ID_BYTES)
  requireFixedBuffer(payload.requestMessageId, FRAME.MESSAGE_ID_BYTES)
  requireUInt(payload[valueName], 8)
  const encoded = Buffer.alloc(25)
  payload.requestSourceId.copy(encoded, 0)
  payload.requestMessageId.copy(encoded, 16)
  encoded[24] = payload[valueName]
  return encoded
}

function crc32(bytes) {
  let crc = 0xffffffff

  for (const byte of bytes) {
    crc ^= byte

    for (let bit = 0; bit < 8; bit++) {
      crc = (crc >>> 1) ^ ((crc & 1) === 1 ? 0xedb88320 : 0)
    }
  }

  return (crc ^ 0xffffffff) >>> 0
}

module.exports = { decodeFrame, encodeFrame, ProtocolError }
