const z32 = require('z32')

const WORLD_KEY_BYTES = 32

function encodeWorldKey(key) {
  if (!key || key.byteLength !== WORLD_KEY_BYTES) {
    throw new Error('World key must be exactly 32 bytes')
  }

  return z32.encode(key)
}

function decodeWorldKey(text) {
  if (typeof text !== 'string') throw new Error('World key must be canonical z32 text')

  let key
  try {
    key = z32.decode(text)
  } catch {
    throw new Error('World key must be canonical z32 text')
  }

  if (key.byteLength !== WORLD_KEY_BYTES || z32.encode(key) !== text) {
    throw new Error('World key must be canonical z32 text for exactly 32 bytes')
  }

  return key
}

module.exports = { encodeWorldKey, decodeWorldKey, WORLD_KEY_BYTES }
