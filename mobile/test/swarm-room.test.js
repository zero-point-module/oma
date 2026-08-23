import assert from 'node:assert/strict'
import test from 'node:test'

import { deriveWorldKey } from '../server/swarm-room.js'

test('deriveWorldKey keeps a 32-byte world key and hashes a room phrase', () => {
  const hex = '11'.repeat(32)

  assert.equal(deriveWorldKey(hex).toString('hex'), hex)
  assert.equal(deriveWorldKey('oma-submission-room').byteLength, 32)
  assert.equal(
    deriveWorldKey('oma-submission-room').toString('hex'),
    deriveWorldKey('oma-submission-room').toString('hex')
  )
})
