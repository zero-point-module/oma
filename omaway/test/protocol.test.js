const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const test = require('node:test')

const vectorsDirectory = path.resolve(__dirname, '../../protocol/vectors')
const manifest = JSON.parse(fs.readFileSync(path.join(vectorsDirectory, 'manifest.json'), 'utf8'))

const hex = (value) => Buffer.from(value, 'hex')

const OMA_A = hex('000102030405060708090a0b0c0d0e0f')
const OMA_B = hex('101112131415161718191a1b1c1d1e1f')
const GATEWAY = Buffer.alloc(16)
const REQUEST_ID = hex('0000000100000001')

const expectedValidMessages = {
  'valid/ack.bin': {
    version: 1,
    type: 0x7e,
    typeName: 'ACK',
    flags: 0x04,
    messageId: hex('0000000200000003'),
    sourceId: OMA_B,
    destinationId: OMA_A,
    payload: {
      acknowledgedSourceId: OMA_A,
      acknowledgedMessageId: REQUEST_ID,
      status: 0x01
    }
  },
  'valid/error.bin': {
    version: 1,
    type: 0x7f,
    typeName: 'ERROR',
    flags: 0x04,
    messageId: hex('0000000000000004'),
    sourceId: GATEWAY,
    destinationId: OMA_A,
    payload: {
      relatedSourceId: OMA_A,
      relatedMessageId: REQUEST_ID,
      errorCode: 0x000b,
      detail: 'unavailable'
    }
  },
  'valid/hello.bin': {
    version: 1,
    type: 0x01,
    typeName: 'HELLO',
    flags: 0x01,
    messageId: hex('0000000100000002'),
    sourceId: OMA_A,
    destinationId: GATEWAY,
    payload: {
      role: 0x01,
      firmwareMajor: 0,
      firmwareMinor: 1,
      firmwarePatch: 0,
      stateSchema: 1,
      capabilityFlags: 0x0f
    }
  },
  'valid/interaction-decision.bin': {
    version: 1,
    type: 0x11,
    typeName: 'INTERACTION_DECISION',
    flags: 0x05,
    messageId: hex('0000000200000001'),
    sourceId: OMA_B,
    destinationId: GATEWAY,
    payload: {
      requestSourceId: OMA_A,
      requestMessageId: REQUEST_ID,
      decision: 0x01
    }
  },
  'valid/interaction-request.bin': {
    version: 1,
    type: 0x10,
    typeName: 'INTERACTION_REQUEST',
    flags: 0x01,
    messageId: REQUEST_ID,
    sourceId: OMA_A,
    destinationId: OMA_B,
    payload: {
      interactionType: 0x01
    }
  },
  'valid/interaction-result.bin': {
    version: 1,
    type: 0x12,
    typeName: 'INTERACTION_RESULT',
    flags: 0x05,
    messageId: hex('0000000200000002'),
    sourceId: OMA_B,
    destinationId: OMA_A,
    payload: {
      requestSourceId: OMA_A,
      requestMessageId: REQUEST_ID,
      result: 0x01
    }
  },
  'valid/peer-list.bin': {
    version: 1,
    type: 0x03,
    typeName: 'PEER_LIST',
    flags: 0x01,
    messageId: hex('0000000000000003'),
    sourceId: GATEWAY,
    destinationId: OMA_A,
    payload: {
      peers: [
        {
          omaId: OMA_B,
          presence: 0x01
        }
      ]
    }
  },
  'valid/presence-update.bin': {
    version: 1,
    type: 0x02,
    typeName: 'PRESENCE_UPDATE',
    flags: 0x01,
    messageId: hex('0000000000000002'),
    sourceId: GATEWAY,
    destinationId: OMA_A,
    payload: {
      presence: 0x01,
      mood: 50,
      energy: 50,
      friendCount: 0
    }
  },
  'valid/world-event.bin': {
    version: 1,
    type: 0x20,
    typeName: 'WORLD_EVENT',
    flags: 0x03,
    messageId: hex('0000000000000001'),
    sourceId: GATEWAY,
    destinationId: GATEWAY,
    payload: {
      sequence: 1n,
      eventType: 0x01
    }
  }
}

const expectedInvalidReasons = {
  'invalid/bad-crc.bin': 'INVALID_CRC',
  'invalid/bad-destination.bin': 'INVALID_DESTINATION',
  'invalid/bad-flags.bin': 'INVALID_FLAGS',
  'invalid/bad-length.bin': 'INVALID_LENGTH',
  'invalid/bad-magic.bin': 'INVALID_MAGIC',
  'invalid/bad-source.bin': 'INVALID_SOURCE',
  'invalid/bad-version.bin': 'UNSUPPORTED_VERSION',
  'invalid/malformed-payload.bin': 'MALFORMED_PAYLOAD',
  'invalid/unknown-type.bin': 'UNKNOWN_MESSAGE_TYPE'
}

test('the codec decodes every valid shared vector', () => {
  let decodeFrame

  try {
    ;({ decodeFrame } = require('../lib/protocol-codec'))
  } catch (error) {
    assert.fail(`The protocol codec is not available: ${error.code}`)
  }

  assert.deepStrictEqual(
    manifest.valid.map((entry) => entry.file).sort(),
    Object.keys(expectedValidMessages).sort()
  )

  for (const entry of manifest.valid) {
    assert.strictEqual(entry.expected, 'accept')

    const frame = fs.readFileSync(path.join(vectorsDirectory, entry.file))
    assert.strictEqual(frame.length, entry.bytes, entry.file)
    assert.deepStrictEqual(decodeFrame(frame), expectedValidMessages[entry.file])
  }
})

test('the codec re-encodes every valid shared vector byte for byte', () => {
  const { decodeFrame, encodeFrame } = require('../lib/protocol-codec')

  assert.strictEqual(typeof encodeFrame, 'function', 'The protocol encoder must be available')

  for (const entry of manifest.valid) {
    const frame = fs.readFileSync(path.join(vectorsDirectory, entry.file))
    assert.deepStrictEqual(encodeFrame(decodeFrame(frame)), frame, entry.file)
  }
})

test('the encoder rejects a wrong fixed-buffer length', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const message = decodeFrame(frame)
  message.messageId = Buffer.alloc(7)

  assert.throws(() => encodeFrame(message), ProtocolError)
})

test('the encoder rejects an integer that would truncate', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/hello.bin'))
  const message = decodeFrame(frame)
  message.payload.firmwareMajor = 256

  assert.throws(() => encodeFrame(message), ProtocolError)
})

test('the encoder rejects an unknown enumeration', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const message = decodeFrame(frame)
  message.payload.interactionType = 257

  assert.throws(() => encodeFrame(message), ProtocolError)
})

test('the encoder rejects frame and payload values that would coerce', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const cases = [
    ['valid/interaction-request.bin', (message) => (message.version = 257)],
    ['valid/interaction-request.bin', (message) => (message.type = 0x110)],
    ['valid/interaction-request.bin', (message) => (message.flags = 0x101)],
    ['valid/presence-update.bin', (message) => (message.payload.presence = 257)],
    ['valid/presence-update.bin', (message) => (message.payload.mood = 256)],
    ['valid/peer-list.bin', (message) => (message.payload.peers[0].presence = 257)],
    ['valid/interaction-decision.bin', (message) => (message.payload.decision = 257)],
    ['valid/interaction-result.bin', (message) => (message.payload.result = 257)],
    ['valid/world-event.bin', (message) => (message.payload.eventType = 257)],
    ['valid/ack.bin', (message) => (message.payload.status = 257)],
    ['valid/error.bin', (message) => (message.payload.errorCode = 0x1000b)]
  ]

  for (const [file, change] of cases) {
    const message = decodeFrame(fs.readFileSync(path.join(vectorsDirectory, file)))
    change(message)
    assert.throws(() => encodeFrame(message), ProtocolError, file)
  }
})

test('the encoder rejects oversized UTF-8 error detail', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/error.bin'))
  const message = decodeFrame(frame)
  message.payload.detail = '😀'.repeat(17)

  assert.throws(() => encodeFrame(message), ProtocolError)
})

test('the encoder rejects invalid identifiers and fixed payload buffers', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const cases = [
    ['valid/interaction-request.bin', (message) => (message.sourceId = GATEWAY)],
    ['valid/interaction-request.bin', (message) => (message.destinationId = GATEWAY)],
    [
      'valid/interaction-decision.bin',
      (message) => (message.payload.requestSourceId = Buffer.alloc(15))
    ],
    ['valid/ack.bin', (message) => (message.payload.acknowledgedMessageId = Buffer.alloc(7))],
    ['valid/error.bin', (message) => (message.payload.relatedSourceId = Buffer.alloc(15))]
  ]

  for (const [file, change] of cases) {
    const message = decodeFrame(fs.readFileSync(path.join(vectorsDirectory, file)))
    change(message)
    assert.throws(() => encodeFrame(message), ProtocolError, file)
  }
})

test('the encoder rejects invalid lengths and frozen flag rules', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const cases = [
    [
      'valid/peer-list.bin',
      (message) => (message.payload.peers = Array(9).fill(message.payload.peers[0]))
    ],
    ['valid/interaction-request.bin', (message) => (message.flags = 0)],
    ['valid/interaction-decision.bin', (message) => (message.flags = 0x04)],
    ['valid/world-event.bin', (message) => (message.flags = 0x01)],
    ['valid/ack.bin', (message) => (message.flags = 0)]
  ]

  for (const [file, change] of cases) {
    const message = decodeFrame(fs.readFileSync(path.join(vectorsDirectory, file)))
    change(message)
    assert.throws(() => encodeFrame(message), ProtocolError, file)
  }
})

test('the encoder reports malformed object inputs as protocol errors', () => {
  const { decodeFrame, encodeFrame, ProtocolError } = require('../lib/protocol-codec')
  const request = decodeFrame(
    fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  )
  const peerList = decodeFrame(fs.readFileSync(path.join(vectorsDirectory, 'valid/peer-list.bin')))
  const cases = [
    () => encodeFrame({ ...request, type: 0x30 }),
    () => encodeFrame({ ...request, payload: null }),
    () => {
      peerList.payload.peers[0] = null
      return encodeFrame(peerList)
    }
  ]

  for (const encode of cases) assert.throws(encode, ProtocolError)
})

test('the codec rejects every invalid shared vector', () => {
  const { decodeFrame, ProtocolError } = require('../lib/protocol-codec')

  assert.deepStrictEqual(
    manifest.invalid.map((entry) => entry.file).sort(),
    Object.keys(expectedInvalidReasons).sort()
  )

  for (const entry of manifest.invalid) {
    assert.strictEqual(entry.expected, 'reject')

    const frame = fs.readFileSync(path.join(vectorsDirectory, entry.file))
    assert.strictEqual(frame.length, entry.bytes, entry.file)
    assert.throws(
      () => decodeFrame(frame),
      (error) => {
        assert.ok(error instanceof ProtocolError, entry.file)
        assert.strictEqual(error.reason, expectedInvalidReasons[entry.file])
        return true
      },
      entry.file
    )
  }
})

test('the constants match the frozen version 1 contract', () => {
  const constants = require('../lib/protocol-constants')

  assert.strictEqual(constants.PROTOCOL_VERSION, 1)
  assert.deepStrictEqual(constants.FRAME, {
    MAGIC_FIRST: 0x4f,
    MAGIC_SECOND: 0x4d,
    HEADER_BYTES: 47,
    CRC_BYTES: 4,
    MIN_BYTES: 51,
    MAX_PAYLOAD_BYTES: 512,
    MAX_BYTES: 563,
    OMA_ID_BYTES: 16,
    MESSAGE_ID_BYTES: 8
  })
  assert.deepStrictEqual(constants.BLE, {
    GATT_VALUE_BYTES: 20,
    FRAGMENT_HEADER_BYTES: 8,
    FRAGMENT_PAYLOAD_BYTES: 12,
    MAX_FRAGMENTS: 48,
    SERVICE_UUID: '0308b9cb-d172-5d29-846f-43e3f01a64fe',
    COMMAND_UUID: '47308375-9f04-557a-bf6e-f6d6c3d2beba',
    EVENT_UUID: 'd57af1c2-b4fd-5324-87c3-c3536547ce88',
    STATUS_UUID: '33a510d1-eaf4-5a94-89b0-7d04fa189ebb'
  })
  assert.deepStrictEqual(constants.TIMEOUTS_MS, {
    BLE_REASSEMBLY: 3000,
    BLE_ACK: 3000,
    PEAR_ROUTE_ACK: 5000,
    INTERACTION_DECISION: 15000
  })
  assert.deepStrictEqual(constants.RETRIES, {
    BLE: 2,
    PEAR_ROUTE: 1
  })
  assert.deepStrictEqual(constants.CAPACITIES, {
    MAX_PEERS: 8,
    MAX_ERROR_DETAIL_BYTES: 64,
    OMA_INBOUND_QUEUE: 8,
    OMA_OUTBOUND_QUEUE: 8,
    PEAR_CHANNEL_QUEUE: 32,
    OMA_DUPLICATE_CACHE: 32,
    OMA_PERSISTED_INTERACTIONS: 16,
    OMAWAY_PENDING_INTERACTIONS: 32,
    OMAWAY_DUPLICATE_CACHE: 256
  })
  assert.deepStrictEqual(constants.PROTOMUX, {
    PROTOCOL: 'oma/1',
    FRAME_MESSAGE: 0,
    WORLD_KEY_BYTES: 32,
    OMAWAY_VERSION_MAX_BYTES: 32
  })
  assert.deepStrictEqual(constants.STATUS, { BYTES: 26 })
  assert.deepStrictEqual(constants.FLAGS, {
    ACK_REQUIRED: 0x01,
    BROADCAST: 0x02,
    RESPONSE: 0x04,
    KNOWN_MASK: 0x07
  })
  assert.deepStrictEqual(constants.MESSAGE_TYPES, {
    HELLO: 0x01,
    PRESENCE_UPDATE: 0x02,
    PEER_LIST: 0x03,
    INTERACTION_REQUEST: 0x10,
    INTERACTION_DECISION: 0x11,
    INTERACTION_RESULT: 0x12,
    WORLD_EVENT: 0x20,
    ACK: 0x7e,
    ERROR: 0x7f
  })
  assert.deepStrictEqual(constants.ERROR_CODES, {
    UNSUPPORTED_VERSION: 0x0001,
    UNKNOWN_MESSAGE_TYPE: 0x0002,
    INVALID_FLAGS: 0x0003,
    INVALID_LENGTH: 0x0004,
    INVALID_CRC: 0x0005,
    INVALID_SOURCE: 0x0006,
    INVALID_DESTINATION: 0x0007,
    FRAGMENT_ORDER: 0x0008,
    FRAGMENT_TIMEOUT: 0x0009,
    QUEUE_FULL: 0x000a,
    DESTINATION_UNAVAILABLE: 0x000b,
    SEQUENCE_GAP: 0x000c,
    INVALID_STATE: 0x000d,
    INTERACTION_TIMEOUT: 0x000e,
    MALFORMED_PAYLOAD: 0x000f,
    INTERNAL_ERROR: 0x0010
  })
})
