import assert from 'node:assert/strict'
import test from 'node:test'

import { FrameHub } from '../server/frame-hub.js'
import { createGreetFrame } from '../src/oma-protocol.js'

const MOBILE_ID = '000102030405060708090a0b0c0d0e0f'
const PEER_ID = '101112131415161718191a1b1c1d1e1f'

function sink() {
  return {
    sent: [],
    send(value) {
      this.sent.push(Buffer.from(value))
    }
  }
}

test('FrameHub binds a mobile source id before it forwards to the swarm', () => {
  const hub = new FrameHub()
  const client = sink()
  const swarmPeer = {
    ...sink(),
    localOmaId: MOBILE_ID,
    remoteOmaId: PEER_ID
  }
  hub.addClient(client, MOBILE_ID)
  hub.addSwarmPeer(swarmPeer)

  const valid = createGreetFrame({
    sourceId: MOBILE_ID,
    destinationId: PEER_ID,
    messageId: '0000000100000001'
  })
  const spoofed = createGreetFrame({
    sourceId: PEER_ID,
    destinationId: MOBILE_ID,
    messageId: '0000000100000002'
  })

  hub.receiveClientFrame(client, valid)
  assert.deepEqual(swarmPeer.sent, [valid])
  assert.throws(() => hub.receiveClientFrame(client, spoofed), /source id/)
  assert.equal(swarmPeer.sent.length, 1)
})

test('FrameHub delivers a swarm frame only to its mobile destination', () => {
  const hub = new FrameHub()
  const destination = sink()
  const other = sink()
  hub.addClient(destination, MOBILE_ID)
  hub.addClient(other, '202122232425262728292a2b2c2d2e2f')

  const frame = createGreetFrame({
    sourceId: PEER_ID,
    destinationId: MOBILE_ID,
    messageId: '0000000100000003'
  })

  hub.receiveSwarmFrame(frame)

  assert.deepEqual(destination.sent, [frame])
  assert.deepEqual(other.sent, [])
})
