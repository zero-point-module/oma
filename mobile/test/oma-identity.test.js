import assert from 'node:assert/strict'
import test from 'node:test'

import { getOrCreateOmaId } from '../src/oma-identity.js'

function memoryStorage(initial = {}) {
  const values = new Map(Object.entries(initial))
  return {
    getItem: (key) => values.get(key) ?? null,
    setItem: (key, value) => values.set(key, value)
  }
}

test('getOrCreateOmaId creates and keeps one nonzero pseudonymous id', () => {
  const storage = memoryStorage()
  let randomCalls = 0
  const fillRandom = (bytes) => {
    randomCalls++
    bytes.fill(0)
    bytes[15] = 0x2a
  }

  const first = getOrCreateOmaId(storage, fillRandom)
  const second = getOrCreateOmaId(storage, fillRandom)

  assert.equal(first, '0000000000000000000000000000002a')
  assert.equal(second, first)
  assert.equal(randomCalls, 1)
})
