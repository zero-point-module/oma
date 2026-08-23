const crypto = require('hypercore-crypto')

const MAX_COUNTER = 0xffffffff

function createMessageIdGenerator(options = {}) {
  const randomBytes = options.randomBytes || crypto.randomBytes
  let nonce = options.nonce === undefined ? copyNonce(randomBytes(4)) : copyNonce(options.nonce)
  let counter = options.counter === undefined ? 1 : requireCounter(options.counter)

  return {
    next() {
      const messageId = Buffer.alloc(8)
      nonce.copy(messageId, 0)
      messageId.writeUInt32BE(counter, 4)
      if (counter === MAX_COUNTER) {
        nonce = copyNonce(randomBytes(4))
        counter = 1
      } else {
        counter += 1
      }
      return messageId
    }
  }
}

function copyNonce(nonce) {
  if (!Buffer.isBuffer(nonce) || nonce.length !== 4) {
    throw new TypeError('message ID nonce must be exactly 4 bytes')
  }
  return Buffer.from(nonce)
}

function requireCounter(counter) {
  if (!Number.isInteger(counter) || counter < 1 || counter > MAX_COUNTER) {
    throw new RangeError('message ID counter must be between 1 and 0xffffffff')
  }
  return counter
}

module.exports = { createMessageIdGenerator }
