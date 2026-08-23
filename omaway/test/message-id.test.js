const { test } = require('brittle')

const { createMessageIdGenerator } = require('../lib/message-id')

test('message IDs use an exact four-byte nonce followed by a big-endian counter', (t) => {
  const nonce = Buffer.from('01020304', 'hex')
  const generator = createMessageIdGenerator({ nonce })

  t.alike(generator.next(), Buffer.from('0102030400000001', 'hex'))
  t.alike(generator.next(), Buffer.from('0102030400000002', 'hex'))
  t.is(nonce.length, 4)
})

test('message IDs emit the last counter then replace the nonce without emitting zero', (t) => {
  const nonces = [Buffer.from('11121314', 'hex'), Buffer.from('21222324', 'hex')]
  let nonceIndex = 1
  const generator = createMessageIdGenerator({
    nonce: nonces[0],
    counter: 0xfffffffe,
    randomBytes(length) {
      t.is(length, 4)
      return nonces[nonceIndex++]
    }
  })

  t.alike(generator.next(), Buffer.from('11121314fffffffe', 'hex'))
  t.alike(generator.next(), Buffer.from('11121314ffffffff', 'hex'))
  t.alike(generator.next(), Buffer.from('2122232400000001', 'hex'))
  t.is(nonceIndex, 2)
})

test('message ID generators obtain an exact four-byte process nonce from hypercore crypto', (t) => {
  const generator = createMessageIdGenerator()
  const messageId = generator.next()

  t.is(messageId.length, 8)
  t.not(messageId.subarray(0, 4).length, 0)
  t.alike(messageId.subarray(4), Buffer.from('00000001', 'hex'))
})

test('message ID generators reject an invalid random nonce immediately', (t) => {
  try {
    createMessageIdGenerator({ randomBytes: () => Buffer.alloc(3) })
    t.fail('invalid random nonce was accepted')
  } catch (error) {
    t.ok(error instanceof TypeError)
  }
})
