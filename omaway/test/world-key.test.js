const { test } = require('brittle')
const { encodeWorldKey, decodeWorldKey } = require('../lib/world-key')

test('world keys encode and decode canonical 32-byte values', (t) => {
  const key = Buffer.from('000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f', 'hex')

  const text = encodeWorldKey(key)

  t.is(text, 'yyyoryarywdyqnyjbefoadeqbhebnrounoktcfaadrpbs8y7daxo')
  t.alike(decodeWorldKey(text), key)
})

test('world keys reject wrong lengths and noncanonical text', (t) => {
  t.exception(() => encodeWorldKey('x'.repeat(32)), /exactly 32 bytes/)
  t.exception(() => encodeWorldKey(Buffer.alloc(31)), /exactly 32 bytes/)
  t.exception(() => decodeWorldKey('y'.repeat(51)), /canonical z32/)
  t.exception(() => decodeWorldKey('Y'.repeat(52)), /canonical z32/)
})
