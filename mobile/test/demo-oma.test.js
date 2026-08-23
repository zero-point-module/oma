import assert from 'node:assert/strict'
import test from 'node:test'

import { DemoOma, DEMO_OMA_ID } from '../server/demo-oma.js'
import { createGreetFrame, decodeOmaFrame } from '../src/oma-protocol.js'

const MOBILE_ID = '000102030405060708090a0b0c0d0e0f'

test('DemoOma returns an accepted interaction result for a greet', () => {
  const demo = new DemoOma({ fillRandom: (bytes) => bytes.fill(9) })
  const request = createGreetFrame({
    sourceId: MOBILE_ID,
    destinationId: DEMO_OMA_ID,
    messageId: '0000000100000001'
  })

  const responses = demo.receive(request).map(decodeOmaFrame)

  assert.equal(responses.length, 2)
  assert.equal(responses[0].typeName, 'ACK')
  assert.equal(responses[1].typeName, 'INTERACTION_RESULT')
  assert.equal(responses[1].sourceId.toString('hex'), DEMO_OMA_ID)
  assert.equal(responses[1].destinationId.toString('hex'), MOBILE_ID)
  assert.equal(responses[1].payload.result, 1)
})
