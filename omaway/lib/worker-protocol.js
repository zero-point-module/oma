const { decodeFrame } = require('./protocol-codec')

const WORKER_MESSAGE_TYPES = Object.freeze({
  PEAR_UPDATING: 'pear:updating',
  PEAR_UPDATED: 'pear:updated',
  PEAR_UPDATE_APPLIED: 'pear:update-applied',
  ROUTE_RESULT: 'route:result',
  WORKER_MESSAGE: 'worker:message'
})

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

    case WORKER_MESSAGE_TYPES.ROUTE_RESULT:
      assertFrame(payload?.frame, type)
      return { frame: payload.frame.toString('base64') }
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

    case WORKER_MESSAGE_TYPES.ROUTE_RESULT: {
      if (typeof payload?.frame !== 'string') malformedPayload(type)

      const frame = Buffer.from(payload.frame, 'base64')
      if (frame.toString('base64') !== payload.frame) malformedPayload(type)
      assertFrame(frame, type)
      return { frame }
    }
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
