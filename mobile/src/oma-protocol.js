import { Buffer } from 'buffer'

import codec from '../../omaway/lib/protocol-codec.js'
import constants from '../../omaway/lib/protocol-constants.js'

if (typeof globalThis.Buffer === 'undefined') globalThis.Buffer = Buffer

const { decodeFrame, encodeFrame } = codec
const { DECISIONS, FLAGS, INTERACTIONS, MESSAGE_TYPES, PROTOCOL_VERSION, RESULTS, ROLES } = constants
const GATEWAY_ID = Buffer.alloc(16)

export function createHelloFrame({ sourceId, messageId }) {
  return encodeFrame({
    version: PROTOCOL_VERSION,
    type: MESSAGE_TYPES.HELLO,
    flags: FLAGS.ACK_REQUIRED,
    messageId: fromHex(messageId, 8, 'message id'),
    sourceId: fromHex(sourceId, 16, 'source id'),
    destinationId: GATEWAY_ID,
    payload: {
      role: ROLES.OMA,
      firmwareMajor: 0,
      firmwareMinor: 1,
      firmwarePatch: 0,
      stateSchema: 1,
      capabilityFlags: 0
    }
  })
}

export function createGreetFrame({ sourceId, destinationId, messageId }) {
  return encodeFrame({
    version: PROTOCOL_VERSION,
    type: MESSAGE_TYPES.INTERACTION_REQUEST,
    flags: FLAGS.ACK_REQUIRED,
    messageId: fromHex(messageId, 8, 'message id'),
    sourceId: fromHex(sourceId, 16, 'source id'),
    destinationId: fromHex(destinationId, 16, 'destination id'),
    payload: { interactionType: INTERACTIONS.GREET }
  })
}

export function createInteractionDecisionFrame({
  sourceId,
  requestSourceId,
  requestMessageId,
  messageId,
  decision = DECISIONS.ACCEPT
}) {
  return encodeFrame({
    version: PROTOCOL_VERSION,
    type: MESSAGE_TYPES.INTERACTION_DECISION,
    flags: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
    messageId: fromHex(messageId, 8, 'message id'),
    sourceId: fromHex(sourceId, 16, 'source id'),
    destinationId: GATEWAY_ID,
    payload: {
      requestSourceId: fromHex(requestSourceId, 16, 'request source id'),
      requestMessageId: fromHex(requestMessageId, 8, 'request message id'),
      decision
    }
  })
}

export function createInteractionResultFrame({
  sourceId,
  destinationId,
  requestSourceId,
  requestMessageId,
  messageId,
  result = RESULTS.ACCEPTED
}) {
  return encodeFrame({
    version: PROTOCOL_VERSION,
    type: MESSAGE_TYPES.INTERACTION_RESULT,
    flags: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
    messageId: fromHex(messageId, 8, 'message id'),
    sourceId: fromHex(sourceId, 16, 'source id'),
    destinationId: fromHex(destinationId, 16, 'destination id'),
    payload: {
      requestSourceId: fromHex(requestSourceId, 16, 'request source id'),
      requestMessageId: fromHex(requestMessageId, 8, 'request message id'),
      result
    }
  })
}

export function decodeOmaFrame(frame) {
  return decodeFrame(Buffer.from(frame))
}

export function randomMessageId(
  fillRandom = (bytes) => globalThis.crypto.getRandomValues(bytes)
) {
  const bytes = new Uint8Array(8)
  fillRandom(bytes)
  return Buffer.from(bytes).toString('hex')
}

function fromHex(value, byteLength, name) {
  if (typeof value !== 'string' || !new RegExp(`^[0-9a-f]{${byteLength * 2}}$`).test(value)) {
    throw new TypeError(`invalid ${name}`)
  }
  return Buffer.from(value, 'hex')
}
