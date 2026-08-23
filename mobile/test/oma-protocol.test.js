import assert from 'node:assert/strict'
import test from 'node:test'

import { createGreetFrame, createHelloFrame, decodeOmaFrame } from '../src/oma-protocol.js'

const MOBILE_ID = '000102030405060708090a0b0c0d0e0f'
const PEER_ID = '101112131415161718191a1b1c1d1e1f'
const MESSAGE_ID = '0000000100000001'

test('createHelloFrame emits a valid mobile OMA hello', () => {
  const decoded = decodeOmaFrame(
    createHelloFrame({ sourceId: MOBILE_ID, messageId: MESSAGE_ID })
  )

  assert.equal(decoded.typeName, 'HELLO')
  assert.equal(decoded.sourceId.toString('hex'), MOBILE_ID)
  assert.equal(decoded.destinationId.toString('hex'), '0'.repeat(32))
  assert.equal(decoded.payload.role, 0x01)
  assert.equal(decoded.payload.stateSchema, 1)
})

test('createGreetFrame emits a valid request for the selected peer', () => {
  const decoded = decodeOmaFrame(
    createGreetFrame({
      sourceId: MOBILE_ID,
      destinationId: PEER_ID,
      messageId: MESSAGE_ID
    })
  )

  assert.equal(decoded.typeName, 'INTERACTION_REQUEST')
  assert.equal(decoded.sourceId.toString('hex'), MOBILE_ID)
  assert.equal(decoded.destinationId.toString('hex'), PEER_ID)
  assert.equal(decoded.payload.interactionType, 0x01)
})

test('browser protocol adapter installs the Buffer global required by the shared codec', async () => {
  const nativeBuffer = globalThis.Buffer
  try {
    delete globalThis.Buffer
    await import(`../src/oma-protocol.js?browser-buffer=${Date.now()}`)
    assert.equal(typeof globalThis.Buffer, 'function')
  } finally {
    globalThis.Buffer = nativeBuffer
  }
})
