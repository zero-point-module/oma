const { FLAGS, FRAME, MESSAGE_TYPES, ROLES } = require('./protocol-constants')
const { encodeFrame } = require('./protocol-codec')

const GATEWAY_ID = Buffer.alloc(FRAME.OMA_ID_BYTES)

function createAckFrame(options) {
  return encodeResponse(options, MESSAGE_TYPES.ACK, {
    acknowledgedSourceId: options.relatedFrame.sourceId,
    acknowledgedMessageId: options.relatedFrame.messageId,
    status: options.status
  })
}

function createErrorFrame(options) {
  return encodeResponse(options, MESSAGE_TYPES.ERROR, {
    relatedSourceId: options.relatedFrame.sourceId,
    relatedMessageId: options.relatedFrame.messageId,
    errorCode: options.errorCode,
    detail: options.detail
  })
}

function createInteractionResultFrame(options) {
  return encodeFrame({
    type: MESSAGE_TYPES.INTERACTION_RESULT,
    flags: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
    messageId: options.messageId,
    sourceId: options.sourceId,
    destinationId: options.destinationId,
    payload: {
      requestSourceId: options.requestSourceId,
      requestMessageId: options.requestMessageId,
      result: options.result
    }
  })
}

function createOmawayHelloFrame(options) {
  return encodeFrame({
    type: MESSAGE_TYPES.HELLO,
    flags: FLAGS.ACK_REQUIRED,
    messageId: options.messageId,
    sourceId: GATEWAY_ID,
    destinationId: options.destinationId,
    payload: {
      role: ROLES.OMAWAY,
      firmwareMajor: options.firmwareMajor,
      firmwareMinor: options.firmwareMinor,
      firmwarePatch: options.firmwarePatch,
      stateSchema: options.stateSchema,
      capabilityFlags: options.capabilityFlags
    }
  })
}

function createPeerListFrame(options) {
  return encodeFrame({
    type: MESSAGE_TYPES.PEER_LIST,
    flags: FLAGS.ACK_REQUIRED,
    messageId: options.messageId,
    sourceId: GATEWAY_ID,
    destinationId: options.destinationId,
    payload: { peers: options.peers }
  })
}

function createWorldEventFrame(options) {
  const messageId = Buffer.alloc(FRAME.MESSAGE_ID_BYTES)
  messageId.writeBigUInt64BE(options.sequence)
  return encodeFrame({
    type: MESSAGE_TYPES.WORLD_EVENT,
    flags: FLAGS.ACK_REQUIRED | FLAGS.BROADCAST,
    messageId,
    sourceId: GATEWAY_ID,
    destinationId: GATEWAY_ID,
    payload: { sequence: options.sequence, eventType: options.eventType }
  })
}

function encodeResponse(options, type, payload) {
  return encodeFrame({
    type,
    flags: FLAGS.RESPONSE,
    messageId: options.messageId,
    sourceId: options.sourceId,
    destinationId: options.destinationId,
    payload
  })
}

module.exports = {
  createAckFrame,
  createErrorFrame,
  createInteractionResultFrame,
  createOmawayHelloFrame,
  createPeerListFrame,
  createWorldEventFrame
}
