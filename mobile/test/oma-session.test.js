import assert from 'node:assert/strict'
import test from 'node:test'

import { OmaSession } from '../src/oma-session.js'
import { decodeOmaFrame } from '../src/oma-protocol.js'
import codec from '../../omaway/lib/protocol-codec.js'
import constants from '../../omaway/lib/protocol-constants.js'

const MOBILE_ID = '000102030405060708090a0b0c0d0e0f'
const PEER_ID = '101112131415161718191a1b1c1d1e1f'

class FakeSocket {
  constructor() {
    this.listeners = new Map()
    this.sent = []
    this.binaryType = null
  }

  addEventListener(type, listener) {
    this.listeners.set(type, listener)
  }

  send(data) {
    this.sent.push(data)
  }

  emit(type, event = {}) {
    this.listeners.get(type)?.(event)
  }
}

test('OmaSession registers the phone and sends a valid greet frame', () => {
  const socket = new FakeSocket()
  const session = new OmaSession({
    omaId: MOBILE_ID,
    createSocket: () => socket,
    fillRandom: (bytes) => bytes.fill(1)
  })

  session.connect('ws://gateway.test/oma')
  socket.emit('open')

  assert.deepEqual(JSON.parse(socket.sent[0]), {
    type: 'register',
    omaId: MOBILE_ID,
    name: 'Oma',
    avatar: 'merle',
    device: 'browser'
  })

  socket.emit('message', {
    data: JSON.stringify({ type: 'registered', peers: [{ omaId: PEER_ID, presence: 1 }] })
  })
  session.greet(PEER_ID)

  const frame = decodeOmaFrame(socket.sent[1])
  assert.equal(session.state.connection, 'connected')
  assert.equal(frame.typeName, 'INTERACTION_REQUEST')
  assert.equal(frame.sourceId.toString('hex'), MOBILE_ID)
  assert.equal(frame.destinationId.toString('hex'), PEER_ID)
})

test('OmaSession applies a binary interaction result from the gateway', () => {
  const socket = new FakeSocket()
  const session = new OmaSession({
    omaId: MOBILE_ID,
    createSocket: () => socket,
    fillRandom: (bytes) => bytes.fill(2)
  })

  session.connect('ws://gateway.test/oma')
  socket.emit('open')
  socket.emit('message', { data: JSON.stringify({ type: 'registered', peers: [] }) })
  session.greet(PEER_ID)

  const request = decodeOmaFrame(socket.sent[1])
  const result = codec.encodeFrame({
    version: 1,
    type: constants.MESSAGE_TYPES.INTERACTION_RESULT,
    flags: constants.FLAGS.ACK_REQUIRED | constants.FLAGS.RESPONSE,
    messageId: Buffer.from('0303030303030303', 'hex'),
    sourceId: Buffer.from(PEER_ID, 'hex'),
    destinationId: Buffer.from(MOBILE_ID, 'hex'),
    payload: {
      requestSourceId: Buffer.from(MOBILE_ID, 'hex'),
      requestMessageId: request.messageId,
      result: constants.RESULTS.ACCEPTED
    }
  })

  socket.emit('message', { data: result })

  assert.deepEqual(session.state.interaction, {
    state: 'accepted',
    destinationId: PEER_ID,
    messageId: request.messageId.toString('hex')
  })
})

test('OmaSession releases a pending greeting when its peer leaves', () => {
  const socket = new FakeSocket()
  const session = new OmaSession({
    omaId: MOBILE_ID,
    createSocket: () => socket,
    fillRandom: (bytes) => bytes.fill(4)
  })

  session.connect('ws://gateway.test/oma')
  socket.emit('open')
  socket.emit('message', {
    data: JSON.stringify({ type: 'registered', peers: [{ omaId: PEER_ID, presence: 1 }] })
  })
  session.greet(PEER_ID)
  socket.emit('message', { data: JSON.stringify({ type: 'registered', peers: [] }) })

  assert.equal(session.state.interaction.state, 'unavailable')
})
