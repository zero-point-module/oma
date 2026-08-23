const { test } = require('brittle')

const {
  ACK_STATUSES,
  CAPACITIES,
  ERROR_CODES,
  FLAGS,
  MESSAGE_TYPES,
  PRESENCE,
  RESULTS,
  ROLES,
  WORLD_EVENTS
} = require('../lib/protocol-constants')
const { decodeFrame, ProtocolError } = require('../lib/protocol-codec')
const {
  createAckFrame,
  createErrorFrame,
  createInteractionResultFrame,
  createOmawayHelloFrame,
  createPeerListFrame,
  createWorldEventFrame
} = require('../lib/frame-factory')

const gateway = Buffer.alloc(16)
const omaA = Buffer.alloc(16, 0x11)
const omaB = Buffer.alloc(16, 0x22)
const requestId = Buffer.from('0102030400000001', 'hex')
const responseId = Buffer.from('0506070800000001', 'hex')
const request = { sourceId: omaA, messageId: requestId }

function decoded(frame) {
  const message = decodeFrame(frame)
  tFrame.ok(Buffer.isBuffer(frame))
  return message
}

let tFrame

test('ACK factories target the direct BLE and Pear hop senders', (t) => {
  tFrame = t
  for (const destinationId of [omaA, gateway]) {
    const message = decoded(
      createAckFrame({
        messageId: responseId,
        sourceId: gateway,
        destinationId,
        relatedFrame: request,
        status: ACK_STATUSES.APPLIED
      })
    )
    t.is(message.type, MESSAGE_TYPES.ACK)
    t.is(message.flags, FLAGS.RESPONSE)
    t.alike(message.sourceId, gateway)
    t.alike(message.destinationId, destinationId)
    t.alike(message.payload, {
      acknowledgedSourceId: omaA,
      acknowledgedMessageId: requestId,
      status: ACK_STATUSES.APPLIED
    })
  }
})

test('ERROR factories preserve references, numeric code, and bounded UTF-8 detail', (t) => {
  tFrame = t
  const detail = '😀'.repeat(CAPACITIES.MAX_ERROR_DETAIL_BYTES / 4)
  const message = decoded(
    createErrorFrame({
      messageId: responseId,
      sourceId: gateway,
      destinationId: omaA,
      relatedFrame: request,
      errorCode: ERROR_CODES.DESTINATION_UNAVAILABLE,
      detail
    })
  )
  t.is(message.type, MESSAGE_TYPES.ERROR)
  t.is(message.flags, FLAGS.RESPONSE)
  t.alike(message.payload.relatedSourceId, omaA)
  t.alike(message.payload.relatedMessageId, requestId)
  t.is(message.payload.errorCode, ERROR_CODES.DESTINATION_UNAVAILABLE)
  t.is(message.payload.detail, detail)
  t.exception(
    () =>
      createErrorFrame({
        messageId: responseId,
        sourceId: gateway,
        destinationId: omaA,
        relatedFrame: request,
        errorCode: ERROR_CODES.INTERNAL_ERROR,
        detail: `${detail}x`
      }),
    ProtocolError
  )
})

test('interaction result factories use exact participant and interaction fields', (t) => {
  tFrame = t
  const message = decoded(
    createInteractionResultFrame({
      messageId: responseId,
      sourceId: omaB,
      destinationId: omaA,
      requestSourceId: omaA,
      requestMessageId: requestId,
      result: RESULTS.ACCEPTED
    })
  )
  t.is(message.flags, FLAGS.ACK_REQUIRED | FLAGS.RESPONSE)
  t.alike(message.payload, {
    requestSourceId: omaA,
    requestMessageId: requestId,
    result: RESULTS.ACCEPTED
  })
})

test('Omaway HELLO factories identify the gateway role and supplied version fields', (t) => {
  tFrame = t
  const message = decoded(
    createOmawayHelloFrame({
      messageId: responseId,
      destinationId: omaA,
      firmwareMajor: 1,
      firmwareMinor: 2,
      firmwarePatch: 3,
      stateSchema: 4,
      capabilityFlags: 0x0f
    })
  )
  t.is(message.flags, FLAGS.ACK_REQUIRED)
  t.alike(message.sourceId, gateway)
  t.alike(message.destinationId, omaA)
  t.alike(message.payload, {
    role: ROLES.OMAWAY,
    firmwareMajor: 1,
    firmwareMinor: 2,
    firmwarePatch: 3,
    stateSchema: 4,
    capabilityFlags: 0x0f
  })
})

test('peer-list factories accept the exact peer limit and reject one more', (t) => {
  tFrame = t
  const peers = Array.from({ length: CAPACITIES.MAX_PEERS }, (_, index) => ({
    omaId: Buffer.alloc(16, index + 1),
    presence: PRESENCE.ONLINE
  }))
  const message = decoded(
    createPeerListFrame({ messageId: responseId, destinationId: omaA, peers })
  )
  t.is(message.flags, FLAGS.ACK_REQUIRED)
  t.alike(message.sourceId, gateway)
  t.alike(message.payload.peers, peers)
  t.exception(
    () =>
      createPeerListFrame({
        messageId: responseId,
        destinationId: omaA,
        peers: [...peers, peers[0]]
      }),
    ProtocolError
  )
})

test('world factories use the big-endian sequence as both payload and message ID', (t) => {
  tFrame = t
  const sequence = 0x0102030405060708n
  const message = decoded(createWorldEventFrame({ sequence, eventType: WORLD_EVENTS.MOOD_BOOST }))
  t.is(message.flags, FLAGS.ACK_REQUIRED | FLAGS.BROADCAST)
  t.alike(message.messageId, Buffer.from('0102030405060708', 'hex'))
  t.alike(message.sourceId, gateway)
  t.alike(message.destinationId, gateway)
  t.is(message.payload.sequence, sequence)
})
