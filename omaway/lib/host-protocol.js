const { decodeFrame } = require('./protocol-codec')

const HOST_MESSAGE_TYPES = Object.freeze({
  APPLY_UPDATE: 'pear:apply-update',
  BLE_CONNECTED: 'ble:connected',
  BLE_DISCONNECTED: 'ble:disconnected',
  OMA_EVENT: 'oma:event',
  BLE_WRITE_RESULT: 'ble:write-result',
  WORLD_MOOD_BOOST: 'world:mood-boost',
  SHUTDOWN: 'worker:shutdown'
})

const MAX_IPC_MESSAGE_BYTES = 1024
const hostMessageTypes = new Set(Object.values(HOST_MESSAGE_TYPES))

class ProtocolMessageError extends Error {
  constructor(code, message) {
    super(message)
    this.name = 'ProtocolMessageError'
    this.code = code
  }
}

function encodeHostMessage(type, payload = null) {
  assertKnownType(type)

  const data = Buffer.from(
    JSON.stringify({
      type,
      payload: encodePayload(type, payload)
    })
  )

  assertBoundedBuffer(data)
  return data
}

function decodeHostMessage(data) {
  assertBoundedBuffer(data)

  let message

  try {
    message = JSON.parse(data.toString())
  } catch {
    throw new ProtocolMessageError('MALFORMED_MESSAGE', 'host message is not valid json')
  }

  assertKnownType(message?.type)

  return {
    type: message.type,
    payload: decodePayload(message.type, message.payload)
  }
}

function encodePayload(type, payload) {
  switch (type) {
    case HOST_MESSAGE_TYPES.APPLY_UPDATE:
    case HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST:
    case HOST_MESSAGE_TYPES.SHUTDOWN:
      if (payload !== null) malformedPayload(type)
      return null

    case HOST_MESSAGE_TYPES.BLE_CONNECTED:
    case HOST_MESSAGE_TYPES.BLE_DISCONNECTED:
      assertOmaId(payload?.omaId, type)
      return { omaId: payload.omaId }

    case HOST_MESSAGE_TYPES.OMA_EVENT:
      assertFrame(payload?.frame, type)
      return { frame: payload.frame.toString('base64') }

    case HOST_MESSAGE_TYPES.BLE_WRITE_RESULT:
      assertBleWriteResult(payload, type)
      return payload.ok
        ? { operationId: payload.operationId, ok: true }
        : { operationId: payload.operationId, ok: false, error: payload.error }
  }
}

function decodePayload(type, payload) {
  switch (type) {
    case HOST_MESSAGE_TYPES.APPLY_UPDATE:
    case HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST:
    case HOST_MESSAGE_TYPES.SHUTDOWN:
      if (payload !== null) malformedPayload(type)
      return null

    case HOST_MESSAGE_TYPES.BLE_CONNECTED:
    case HOST_MESSAGE_TYPES.BLE_DISCONNECTED:
      assertOmaId(payload?.omaId, type)
      return { omaId: payload.omaId }

    case HOST_MESSAGE_TYPES.OMA_EVENT: {
      if (typeof payload?.frame !== 'string') malformedPayload(type)

      const frame = Buffer.from(payload.frame, 'base64')
      if (frame.toString('base64') !== payload.frame) malformedPayload(type)
      assertFrame(frame, type)
      return { frame }
    }

    case HOST_MESSAGE_TYPES.BLE_WRITE_RESULT:
      assertBleWriteResult(payload, type)
      return payload.ok
        ? { operationId: payload.operationId, ok: true }
        : { operationId: payload.operationId, ok: false, error: payload.error }
  }
}

function assertBoundedBuffer(data) {
  if (!Buffer.isBuffer(data)) {
    throw new ProtocolMessageError('MALFORMED_MESSAGE', 'host message must be a buffer')
  }
  if (data.length > MAX_IPC_MESSAGE_BYTES) {
    throw new ProtocolMessageError('MESSAGE_TOO_LARGE', 'host message exceeds 1024 bytes')
  }
}

function assertKnownType(type) {
  if (!hostMessageTypes.has(type)) {
    throw new ProtocolMessageError('UNKNOWN_MESSAGE_TYPE', `unknown host message type: ${type}`)
  }
}

function assertOmaId(omaId, type) {
  if (typeof omaId !== 'string' || !/^[0-9a-f]{32}$/.test(omaId) || /^0+$/.test(omaId)) {
    malformedPayload(type)
  }
}

function assertBleWriteResult(payload, type) {
  if (
    !Number.isInteger(payload?.operationId) ||
    payload.operationId < 1 ||
    payload.operationId > 0xffffffff
  ) {
    malformedPayload(type)
  }
  if (typeof payload.ok !== 'boolean') malformedPayload(type)
  if (payload.ok) {
    if (Object.prototype.hasOwnProperty.call(payload, 'error')) malformedPayload(type)
  } else if (
    typeof payload.error !== 'string' ||
    Buffer.byteLength(payload.error) < 1 ||
    Buffer.byteLength(payload.error) > 64
  ) {
    malformedPayload(type)
  }
}

function assertFrame(frame, type) {
  if (!Buffer.isBuffer(frame)) malformedPayload(type)

  try {
    decodeFrame(frame)
  } catch {
    malformedPayload(type)
  }
}

function malformedPayload(type) {
  throw new ProtocolMessageError('MALFORMED_PAYLOAD', `invalid payload for ${type}`)
}

module.exports = {
  HOST_MESSAGE_TYPES,
  MAX_IPC_MESSAGE_BYTES,
  ProtocolMessageError,
  decodeHostMessage,
  encodeHostMessage
}
