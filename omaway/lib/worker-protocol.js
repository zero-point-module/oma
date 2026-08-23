const { decodeFrame } = require('./protocol-codec')

const WORKER_MESSAGE_TYPES = Object.freeze({
  PEAR_UPDATING: 'pear:updating',
  PEAR_UPDATED: 'pear:updated',
  PEAR_UPDATE_APPLIED: 'pear:update-applied',
  BLE_SEND: 'ble:send',
  WORLD_READY: 'world:ready',
  STARTUP_ERROR: 'worker:startup-error',
  SHUTDOWN_COMPLETE: 'worker:shutdown-complete',
  WORKER_MESSAGE: 'worker:message',
  STATUS: 'worker:status'
})

const STARTUP_ERROR_CODES = new Set([
  'STORAGE_IN_USE',
  'STORAGE_OPEN_TIMEOUT',
  'STORAGE_OPEN_FAILED'
])

const MAX_IPC_MESSAGE_BYTES = 1024
const workerMessageTypes = new Set(Object.values(WORKER_MESSAGE_TYPES))

class ProtocolMessageError extends Error {
  constructor(code, message) {
    super(message)
    this.name = 'ProtocolMessageError'
    this.code = code
  }
}

function encodeWorkerMessage(type, payload = null) {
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

function decodeWorkerMessage(data) {
  assertBoundedBuffer(data)

  let message

  try {
    message = JSON.parse(data.toString())
  } catch {
    throw new ProtocolMessageError('MALFORMED_MESSAGE', 'worker message is not valid json')
  }

  assertKnownType(message?.type)

  return {
    type: message.type,
    payload: decodePayload(message.type, message.payload)
  }
}

function encodePayload(type, payload) {
  switch (type) {
    case WORKER_MESSAGE_TYPES.PEAR_UPDATING:
    case WORKER_MESSAGE_TYPES.PEAR_UPDATED:
    case WORKER_MESSAGE_TYPES.PEAR_UPDATE_APPLIED:
      if (payload !== null) malformedPayload(type)
      return null

    case WORKER_MESSAGE_TYPES.WORKER_MESSAGE:
      assertText(payload?.text, type)
      return { text: payload.text }

    case WORKER_MESSAGE_TYPES.STATUS:
      assertStatus(payload, type)
      return { ...payload }

    case WORKER_MESSAGE_TYPES.BLE_SEND:
      assertOperationId(payload?.operationId, type)
      assertFrame(payload?.frame, type)
      return { operationId: payload.operationId, frame: payload.frame.toString('base64') }

    case WORKER_MESSAGE_TYPES.WORLD_READY:
      assertWorldReady(payload, type)
      return { worldKey: payload.worldKey, publisher: payload.publisher }

    case WORKER_MESSAGE_TYPES.STARTUP_ERROR:
      assertStartupError(payload, type)
      return { code: payload.code, detail: payload.detail }

    case WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE:
      assertExitCode(payload?.exitCode, type)
      return { exitCode: payload.exitCode }
  }
}

function decodePayload(type, payload) {
  switch (type) {
    case WORKER_MESSAGE_TYPES.PEAR_UPDATING:
    case WORKER_MESSAGE_TYPES.PEAR_UPDATED:
    case WORKER_MESSAGE_TYPES.PEAR_UPDATE_APPLIED:
      if (payload !== null) malformedPayload(type)
      return null

    case WORKER_MESSAGE_TYPES.WORKER_MESSAGE:
      assertText(payload?.text, type)
      return { text: payload.text }

    case WORKER_MESSAGE_TYPES.STATUS:
      assertStatus(payload, type)
      return { ...payload }

    case WORKER_MESSAGE_TYPES.BLE_SEND: {
      assertOperationId(payload?.operationId, type)
      if (typeof payload?.frame !== 'string') malformedPayload(type)

      const frame = Buffer.from(payload.frame, 'base64')
      if (frame.toString('base64') !== payload.frame) malformedPayload(type)
      assertFrame(frame, type)
      return { operationId: payload.operationId, frame }
    }

    case WORKER_MESSAGE_TYPES.WORLD_READY:
      assertWorldReady(payload, type)
      return { worldKey: payload.worldKey, publisher: payload.publisher }

    case WORKER_MESSAGE_TYPES.STARTUP_ERROR:
      assertStartupError(payload, type)
      return { code: payload.code, detail: payload.detail }

    case WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE:
      assertExitCode(payload?.exitCode, type)
      return { exitCode: payload.exitCode }
  }
}

function assertBoundedBuffer(data) {
  if (!Buffer.isBuffer(data)) {
    throw new ProtocolMessageError('MALFORMED_MESSAGE', 'worker message must be a buffer')
  }
  if (data.length > MAX_IPC_MESSAGE_BYTES) {
    throw new ProtocolMessageError('MESSAGE_TOO_LARGE', 'worker message exceeds 1024 bytes')
  }
}

function assertKnownType(type) {
  if (!workerMessageTypes.has(type)) {
    throw new ProtocolMessageError('UNKNOWN_MESSAGE_TYPE', `unknown worker message type: ${type}`)
  }
}

function assertText(text, type) {
  if (typeof text !== 'string' || text.length === 0) malformedPayload(type)
}

function assertOperationId(operationId, type) {
  if (!Number.isInteger(operationId) || operationId < 1 || operationId > 0xffffffff) {
    malformedPayload(type)
  }
}

function assertExitCode(exitCode, type) {
  if (!Number.isInteger(exitCode) || exitCode < 0 || exitCode > 255) malformedPayload(type)
}

function assertWorldReady(payload, type) {
  const { decodeWorldKey, encodeWorldKey } = require('./world-key')
  if (typeof payload?.publisher !== 'boolean' || typeof payload?.worldKey !== 'string') {
    malformedPayload(type)
  }
  try {
    if (encodeWorldKey(decodeWorldKey(payload.worldKey)) !== payload.worldKey) {
      malformedPayload(type)
    }
  } catch {
    malformedPayload(type)
  }
}

function assertStartupError(payload, type) {
  if (!STARTUP_ERROR_CODES.has(payload?.code)) malformedPayload(type)
  if (typeof payload.detail !== 'string' || Buffer.byteLength(payload.detail) > 128) {
    malformedPayload(type)
  }
}

function assertStatus(payload, type) {
  const keys = [
    'role',
    'worldKey',
    'selectedOma',
    'connectedOma',
    'ble',
    'updater',
    'world',
    'worldPeers',
    'pendingInteractions',
    'version'
  ]
  if (
    !payload ||
    Object.keys(payload).length !== keys.length ||
    Object.keys(payload).some((key) => !keys.includes(key))
  ) {
    malformedPayload(type)
  }
  if (!['publisher', 'reader'].includes(payload.role)) malformedPayload(type)
  assertWorldReady({ worldKey: payload.worldKey, publisher: payload.role === 'publisher' }, type)
  const oma = (value, automatic) =>
    value === 'none' ||
    (automatic && value === 'automatic') ||
    (/^[0-9a-f]{32}$/.test(value || '') && !/^0+$/.test(value))
  if (!oma(payload.selectedOma, true) || !oma(payload.connectedOma, false)) {
    malformedPayload(type)
  }
  if (
    !['waiting', 'scanning', 'connecting', 'connected', 'reconnecting', 'error'].includes(
      payload.ble
    )
  ) {
    malformedPayload(type)
  }
  if (!['disabled', 'idle', 'updating', 'updated', 'applied', 'error'].includes(payload.updater)) {
    malformedPayload(type)
  }
  if (!['blocked', 'starting', 'online', 'stopping', 'offline', 'error'].includes(payload.world)) {
    malformedPayload(type)
  }
  if (
    !Number.isSafeInteger(payload.worldPeers) ||
    payload.worldPeers < 0 ||
    !Number.isSafeInteger(payload.pendingInteractions) ||
    payload.pendingInteractions < 0
  ) {
    malformedPayload(type)
  }
  if (
    typeof payload.version !== 'string' ||
    payload.version.length === 0 ||
    Buffer.byteLength(payload.version) > 32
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
  WORKER_MESSAGE_TYPES,
  MAX_IPC_MESSAGE_BYTES,
  ProtocolMessageError,
  decodeWorkerMessage,
  encodeWorkerMessage
}
