const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const test = require('node:test')

const { BLE, ERROR_CODES, PROTOCOL_VERSION, TIMEOUTS_MS } = require('../lib/protocol-constants')

const vectorsDirectory = path.resolve(__dirname, '../../protocol/vectors')
const manifest = JSON.parse(fs.readFileSync(path.join(vectorsDirectory, 'manifest.json'), 'utf8'))
const invalidReasons = {
  'invalid/bad-crc.bin': 'INVALID_CRC',
  'invalid/bad-destination.bin': 'INVALID_DESTINATION',
  'invalid/bad-flags.bin': 'INVALID_FLAGS',
  'invalid/bad-length.bin': 'INVALID_LENGTH',
  'invalid/bad-magic.bin': 'INVALID_MAGIC',
  'invalid/bad-source.bin': 'INVALID_SOURCE',
  'invalid/bad-version.bin': 'UNSUPPORTED_VERSION',
  'invalid/malformed-payload.bin': 'MALFORMED_PAYLOAD',
  'invalid/unknown-type.bin': 'UNKNOWN_MESSAGE_TYPE'
}

test('fragmentFrame splits a valid frame into exact version 1 fragments', () => {
  let fragmentFrame

  try {
    ;({ fragmentFrame } = require('../lib/ble-codec'))
  } catch (error) {
    assert.fail(`BLE codec is not available: ${error.code}`)
  }

  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const transferId = 0x1234
  const fragments = fragmentFrame(frame, transferId)

  assert.equal(fragments.length, 5)
  assert.deepEqual(
    fragments.map((fragment) => fragment.length),
    [BLE.GATT_VALUE_BYTES, BLE.GATT_VALUE_BYTES, BLE.GATT_VALUE_BYTES, BLE.GATT_VALUE_BYTES, 12]
  )

  for (const [index, fragment] of fragments.entries()) {
    const expectedChunk = frame.subarray(
      index * BLE.FRAGMENT_PAYLOAD_BYTES,
      (index + 1) * BLE.FRAGMENT_PAYLOAD_BYTES
    )

    assert.equal(fragment[0], 0xa7)
    assert.equal(fragment[1], PROTOCOL_VERSION)
    assert.equal(fragment.readUInt16BE(2), transferId)
    assert.equal(fragment[4], index)
    assert.equal(fragment[5], fragments.length)
    assert.equal(fragment[6], expectedChunk.length)
    assert.equal(fragment[7], 0)
    assert.deepEqual(fragment.subarray(BLE.FRAGMENT_HEADER_BYTES), expectedChunk)
  }

  assert.deepEqual(
    Buffer.concat(fragments.map((fragment) => fragment.subarray(BLE.FRAGMENT_HEADER_BYTES))),
    frame
  )
})

test('FragmentReassembler returns a canonical frame only after the final fragment', () => {
  let FragmentReassembler
  let fragmentFrame

  try {
    ;({ FragmentReassembler, fragmentFrame } = require('../lib/ble-codec'))
  } catch (error) {
    assert.fail(`BLE codec is not available: ${error.code}`)
  }

  assert.equal(typeof FragmentReassembler, 'function')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const fragments = fragmentFrame(frame, 1)
  const reassembler = new FragmentReassembler()

  for (const fragment of fragments.slice(0, -1)) {
    assert.equal(reassembler.push(fragment), null)
  }

  assert.deepEqual(reassembler.push(fragments.at(-1)), frame)
})

test('fragmentFrame rejects invalid transfer ids', () => {
  const { fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))

  for (const transferId of [0, -1, 0x10000, 1.5]) {
    assert.throws(
      () => fragmentFrame(frame, transferId),
      (error) => error instanceof RangeError && error.message === 'invalid BLE transfer id'
    )
  }
})

test('fragmentFrame validates the canonical frame before splitting', () => {
  const { fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'invalid/bad-crc.bin'))

  assert.throws(
    () => fragmentFrame(frame, 1),
    (error) => error.reason === 'INVALID_CRC'
  )
})

test('FragmentReassembler rejects bad magic without changing transfer state', () => {
  const { BleFragmentError, FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const fragments = fragmentFrame(frame, 1)
  const malformed = Buffer.from(fragments[0])
  const reassembler = new FragmentReassembler()
  malformed[0] = 0

  assert.throws(
    () => reassembler.push(malformed),
    (error) => error instanceof BleFragmentError && error.reason === 'INVALID_FRAGMENT_MAGIC'
  )

  let result = null
  for (const fragment of fragments) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('FragmentReassembler rejects malformed fragment headers before transfer state', () => {
  const { BleFragmentError, FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const valid = fragmentFrame(frame, 1)[0]
  const cases = [
    ['INVALID_FRAGMENT_LENGTH', valid.subarray(0, 7)],
    ['INVALID_FRAGMENT_LENGTH', Buffer.concat([valid, Buffer.from([0])])],
    ['UNSUPPORTED_FRAGMENT_VERSION', changeByte(valid, 1, 2)],
    ['INVALID_TRANSFER_ID', changeUInt16(valid, 2, 0)],
    ['INVALID_FRAGMENT_COUNT', changeByte(valid, 5, 0)],
    ['INVALID_FRAGMENT_COUNT', changeByte(valid, 5, BLE.MAX_FRAGMENTS + 1)],
    ['INVALID_FRAGMENT_INDEX', changeByte(valid, 4, valid[5])],
    ['INVALID_CHUNK_LENGTH', changeByte(valid, 6, BLE.FRAGMENT_PAYLOAD_BYTES + 1)],
    ['INVALID_FRAGMENT_LENGTH', changeByte(valid, 6, BLE.FRAGMENT_PAYLOAD_BYTES - 1)],
    ['INVALID_FRAGMENT_RESERVED', changeByte(valid, 7, 1)],
    [
      'INVALID_CHUNK_LENGTH',
      changeByte(valid.subarray(0, valid.length - 1), 6, BLE.FRAGMENT_PAYLOAD_BYTES - 1)
    ]
  ]

  for (const [reason, fragment] of cases) {
    const reassembler = new FragmentReassembler()
    assert.throws(
      () => reassembler.push(fragment),
      (error) => error instanceof BleFragmentError && error.reason === reason,
      reason
    )
  }
})

test('FragmentReassembler cancels an out-of-order transfer', () => {
  const { BleFragmentError, FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const firstTransfer = fragmentFrame(frame, 1)
  const secondTransfer = fragmentFrame(frame, 2)
  const reassembler = new FragmentReassembler()

  assert.equal(reassembler.push(firstTransfer[0]), null)
  assert.throws(
    () => reassembler.push(firstTransfer[2]),
    (error) => error instanceof BleFragmentError && error.reason === 'FRAGMENT_ORDER'
  )

  let result = null
  for (const fragment of secondTransfer) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('FragmentReassembler ignores an exact duplicate of the last fragment', () => {
  const { FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const fragments = fragmentFrame(frame, 1)
  const reassembler = new FragmentReassembler()

  assert.equal(reassembler.push(fragments[0]), null)
  assert.equal(reassembler.push(Buffer.from(fragments[0])), null)

  let result = null
  for (const fragment of fragments.slice(1)) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('FragmentReassembler ignores a duplicate final fragment after completion', () => {
  const { FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const firstTransfer = fragmentFrame(frame, 1)
  const secondTransfer = fragmentFrame(frame, 2)
  const reassembler = new FragmentReassembler()

  let result = null
  for (const fragment of firstTransfer) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
  assert.equal(reassembler.push(Buffer.from(firstTransfer.at(-1))), null)

  for (const fragment of secondTransfer) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('FragmentReassembler expires an incomplete transfer after 3000 ms', () => {
  const { FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const firstTransfer = fragmentFrame(frame, 1)
  const secondTransfer = fragmentFrame(frame, 2)
  const errors = []
  let scheduled = null
  const reassembler = new FragmentReassembler({
    onError: (error) => errors.push(error),
    setTimer(callback, delay) {
      scheduled = { callback, delay, cleared: false }
      return scheduled
    },
    clearTimer(timer) {
      timer.cleared = true
    }
  })

  assert.equal(reassembler.push(firstTransfer[0]), null)
  assert.ok(scheduled, 'reassembly timeout was not scheduled')
  assert.equal(scheduled.delay, TIMEOUTS_MS.BLE_REASSEMBLY)
  scheduled.callback()
  assert.equal(errors.length, 1)
  assert.equal(errors[0].reason, 'FRAGMENT_TIMEOUT')
  assert.equal(errors[0].wireCode, ERROR_CODES.FRAGMENT_TIMEOUT)

  let result = null
  for (const fragment of secondTransfer) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('FragmentReassembler records completion only after canonical validation', () => {
  const { BleFragmentError, FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const corruptedTransfer = fragmentFrame(frame, 1).map((fragment) => Buffer.from(fragment))
  const validTransfer = fragmentFrame(frame, 2)
  const corruptedFinal = corruptedTransfer.at(-1)
  corruptedFinal[corruptedFinal.length - 1] ^= 0xff
  const reassembler = new FragmentReassembler()

  for (const fragment of corruptedTransfer.slice(0, -1)) {
    assert.equal(reassembler.push(fragment), null)
  }
  assert.throws(
    () => reassembler.push(corruptedFinal),
    (error) => error.reason === 'INVALID_CRC'
  )
  assert.throws(
    () => reassembler.push(corruptedFinal),
    (error) => error instanceof BleFragmentError && error.reason === 'FRAGMENT_ORDER'
  )

  let result = null
  for (const fragment of validTransfer) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('FragmentReassembler reset cancels timeout and releases transfer state', () => {
  const { FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const fragments = fragmentFrame(frame, 1)
  const errors = []
  let scheduled = null
  const reassembler = new FragmentReassembler({
    onError: (error) => errors.push(error),
    setTimer(callback, delay) {
      scheduled = { callback, delay, cleared: false }
      return scheduled
    },
    clearTimer(timer) {
      timer.cleared = true
    }
  })

  assert.equal(reassembler.push(fragments[0]), null)
  assert.ok(scheduled)
  assert.equal(typeof reassembler.reset, 'function')
  if (typeof reassembler.reset !== 'function') return
  reassembler.reset()
  assert.equal(scheduled.cleared, true)
  scheduled.callback()
  assert.deepEqual(errors, [])

  let result = null
  for (const fragment of fragments) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('every valid shared frame survives BLE split and reassembly byte for byte', () => {
  const { FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const reassembler = new FragmentReassembler()

  for (const [index, entry] of manifest.valid.entries()) {
    const frame = fs.readFileSync(path.join(vectorsDirectory, entry.file))
    let result = null
    for (const fragment of fragmentFrame(frame, index + 1)) {
      result = reassembler.push(fragment)
    }
    assert.deepEqual(result, frame, entry.file)
  }
})

test('every invalid shared frame fails after BLE reassembly for the expected reason', () => {
  const { FragmentReassembler } = require('../lib/ble-codec')

  for (const [index, entry] of manifest.invalid.entries()) {
    const frame = fs.readFileSync(path.join(vectorsDirectory, entry.file))
    const fragments = fragmentUnchecked(frame, index + 1)
    const reassembler = new FragmentReassembler()

    for (const fragment of fragments.slice(0, -1)) {
      assert.equal(reassembler.push(fragment), null, entry.file)
    }
    assert.throws(
      () => reassembler.push(fragments.at(-1)),
      (error) => error.reason === invalidReasons[entry.file],
      entry.file
    )
  }
})

test('FragmentReassembler cancels a conflicting duplicate', () => {
  const { BleFragmentError, FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const firstTransfer = fragmentFrame(frame, 1)
  const secondTransfer = fragmentFrame(frame, 2)
  const conflicting = Buffer.from(firstTransfer[0])
  conflicting[BLE.FRAGMENT_HEADER_BYTES] ^= 0xff
  const reassembler = new FragmentReassembler()

  assert.equal(reassembler.push(firstTransfer[0]), null)
  assert.throws(
    () => reassembler.push(conflicting),
    (error) =>
      error instanceof BleFragmentError &&
      error.reason === 'FRAGMENT_ORDER' &&
      error.wireCode === ERROR_CODES.FRAGMENT_ORDER
  )

  let result = null
  for (const fragment of secondTransfer) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

test('FragmentReassembler ignores a stale timeout after fragment progress', () => {
  const { FragmentReassembler, fragmentFrame } = require('../lib/ble-codec')
  const frame = fs.readFileSync(path.join(vectorsDirectory, 'valid/interaction-request.bin'))
  const fragments = fragmentFrame(frame, 1)
  const errors = []
  const timers = []
  const reassembler = new FragmentReassembler({
    onError: (error) => errors.push(error),
    setTimer(callback, delay) {
      const timer = { callback, delay, cleared: false }
      timers.push(timer)
      return timer
    },
    clearTimer(timer) {
      timer.cleared = true
    }
  })

  assert.equal(reassembler.push(fragments[0]), null)
  assert.equal(reassembler.push(fragments[1]), null)
  assert.equal(timers.length, 2)
  assert.equal(timers[0].cleared, true)
  timers[0].callback()
  assert.deepEqual(errors, [])

  let result = null
  for (const fragment of fragments.slice(2)) result = reassembler.push(fragment)
  assert.deepEqual(result, frame)
})

function changeByte(source, offset, value) {
  const copy = Buffer.from(source)
  copy[offset] = value
  return copy
}

function changeUInt16(source, offset, value) {
  const copy = Buffer.from(source)
  copy.writeUInt16BE(value, offset)
  return copy
}

function fragmentUnchecked(frame, transferId) {
  const count = Math.ceil(frame.length / BLE.FRAGMENT_PAYLOAD_BYTES)
  const fragments = []

  for (let index = 0; index < count; index++) {
    const chunk = frame.subarray(
      index * BLE.FRAGMENT_PAYLOAD_BYTES,
      (index + 1) * BLE.FRAGMENT_PAYLOAD_BYTES
    )
    const fragment = Buffer.alloc(BLE.FRAGMENT_HEADER_BYTES + chunk.length)
    fragment[0] = 0xa7
    fragment[1] = PROTOCOL_VERSION
    fragment.writeUInt16BE(transferId, 2)
    fragment[4] = index
    fragment[5] = count
    fragment[6] = chunk.length
    chunk.copy(fragment, BLE.FRAGMENT_HEADER_BYTES)
    fragments.push(fragment)
  }

  return fragments
}
