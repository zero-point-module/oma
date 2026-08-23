const { test } = require('brittle')
const { BleDelivery, BleDeliveryError } = require('../lib/ble-delivery')
const {
  ACK_STATUSES,
  ERROR_CODES,
  FLAGS,
  INTERACTIONS,
  MESSAGE_TYPES,
  TIMEOUTS_MS
} = require('../lib/protocol-constants')
const { encodeFrame } = require('../lib/protocol-codec')

const LOCAL = Buffer.alloc(16, 0x22)
const SOURCE = Buffer.alloc(16, 0x11)
const OTHER = Buffer.alloc(16, 0x33)
const GATEWAY = Buffer.alloc(16)

function frame(id = 1, ack = true, source = SOURCE) {
  if (ack) {
    return encodeFrame({
      type: MESSAGE_TYPES.INTERACTION_REQUEST,
      flags: FLAGS.ACK_REQUIRED,
      messageId: Buffer.alloc(8, id),
      sourceId: source,
      destinationId: LOCAL,
      payload: { interactionType: INTERACTIONS.GREET }
    })
  }
  return encodeFrame({
    type: MESSAGE_TYPES.HELLO,
    flags: 0,
    messageId: Buffer.alloc(8, id),
    sourceId: GATEWAY,
    destinationId: LOCAL,
    payload: {
      role: 2,
      firmwareMajor: 1,
      firmwareMinor: 0,
      firmwarePatch: 0,
      stateSchema: 1,
      capabilityFlags: 0
    }
  })
}

function response(sent, options = {}) {
  const type = options.type || MESSAGE_TYPES.ACK
  const sourceId = options.sourceId || LOCAL
  const destinationId = options.destinationId || sent.subarray(13, 29)
  const relatedSource = options.relatedSource || sent.subarray(13, 29)
  const relatedMessage = options.relatedMessage || sent.subarray(5, 13)
  return encodeFrame({
    type,
    flags: FLAGS.RESPONSE,
    messageId: Buffer.alloc(8, options.id || 9),
    sourceId,
    destinationId,
    payload:
      type === MESSAGE_TYPES.ACK
        ? {
            acknowledgedSourceId: relatedSource,
            acknowledgedMessageId: relatedMessage,
            status: options.status ?? ACK_STATUSES.APPLIED
          }
        : {
            relatedSourceId: relatedSource,
            relatedMessageId: relatedMessage,
            errorCode: options.errorCode || ERROR_CODES.DESTINATION_UNAVAILABLE,
            detail: 'remote'
          }
  })
}

function deferred() {
  let resolve
  let reject
  const promise = new Promise((yes, no) => {
    resolve = yes
    reject = no
  })
  return { promise, resolve, reject }
}

function fixture(options = {}) {
  const sends = []
  const timers = []
  const cleared = []
  const delivery = new BleDelivery({
    localOmaId: LOCAL,
    sendPhysical(bytes) {
      const write = deferred()
      sends.push({ frame: bytes, write })
      return write.promise
    },
    setTimer(callback, delay) {
      const timer = { callback, delay, cleared: false }
      timers.push(timer)
      return timer
    },
    clearTimer(timer) {
      timer.cleared = true
      cleared.push(timer)
    },
    ...options
  })
  return { delivery, sends, timers, cleared }
}

function commit(f, bytes, results = []) {
  const slot = f.delivery.reserve()
  f.delivery.commit(slot, bytes, (result) => results.push(result))
  return results
}

async function settle() {
  await Promise.resolve()
  await Promise.resolve()
}

async function write(f, index, result = { ok: true }) {
  f.sends[index].write.resolve(result)
  await settle()
}

test('1 no-ACK completes only after physical success and creates no timer', async (t) => {
  const f = fixture()
  const results = commit(f, frame(1, false))
  t.is(f.sends.length, 1)
  t.is(results.length, 0)
  t.is(f.timers.length, 0)
  await write(f, 0)
  t.is(f.timers.length, 0)
  t.is(results.length, 1)
  t.ok(results[0].ok)
  t.is(results[0].response, null)
})

test('2 ACK timer starts only after physical success', async (t) => {
  const f = fixture()
  commit(f, frame())
  t.is(f.timers.length, 0)
  await write(f, 0)
  t.is(f.timers.length, 1)
  t.is(f.timers[0].delay, TIMEOUTS_MS.BLE_ACK)
})

test('3 matching ACK succeeds, cancels timer, and advances FIFO', async (t) => {
  const f = fixture()
  const first = commit(f, frame(1))
  commit(f, frame(2))
  await write(f, 0)
  t.ok(f.delivery.receiveFrame(response(frame(1))))
  t.ok(first[0].ok)
  t.ok(f.timers[0].cleared)
  t.is(f.sends.length, 2)
})

test('4 matching ERROR reports numeric remote error without retry', async (t) => {
  const f = fixture()
  const results = commit(f, frame())
  await write(f, 0)
  const errorFrame = response(frame(), {
    type: MESSAGE_TYPES.ERROR,
    errorCode: ERROR_CODES.QUEUE_FULL
  })
  t.ok(f.delivery.receiveFrame(errorFrame))
  t.is(results[0].code, 'REMOTE_ERROR')
  t.is(results[0].response.payload.errorCode, ERROR_CODES.QUEUE_FULL)
  t.is(f.sends.length, 1)
})

test('5 exactly two retries precede final ACK timeout', async (t) => {
  const f = fixture()
  const results = commit(f, frame())
  for (let attempt = 0; attempt < 3; attempt++) {
    await write(f, attempt)
    f.timers[attempt].callback()
  }
  t.is(f.sends.length, 3)
  t.is(results.length, 1)
  t.is(results[0].code, 'ACK_TIMEOUT')
})

test('6 retries preserve copied canonical bytes across unique writes', async (t) => {
  const f = fixture()
  const original = frame()
  const expected = Buffer.from(original)
  commit(f, original)
  original.fill(0)
  for (let attempt = 0; attempt < 2; attempt++) {
    await write(f, attempt)
    f.timers[attempt].callback()
  }
  t.is(f.sends.length, 3)
  t.ok(f.sends.every((send) => send.frame.equals(expected)))
  t.is(new Set(f.sends.map((send) => send.write)).size, 3)
})

test('7 capacity counts active, queued, and reserved slots', async (t) => {
  const f = fixture()
  commit(f, frame(1, false))
  const slots = []
  for (let index = 0; index < 7; index++) slots.push(f.delivery.reserve())
  t.is(f.delivery.size, 8)
  t.is(f.delivery.reserve(), null)
  f.delivery.cancel(slots.pop())
  const extraResults = commit(f, frame(2, false))
  t.is(f.delivery.size, 8)
  await write(f, 0)
  t.ok(f.delivery.reserve())
  t.is(extraResults.length, 0)
})

test('8 FIFO permits only one physical write including drain state', async (t) => {
  const f = fixture()
  const first = commit(f, frame(1))
  commit(f, frame(2, false))
  await write(f, 0)
  f.timers[0].callback()
  t.is(f.sends.length, 2)
  t.ok(f.delivery.receiveFrame(response(frame(1))))
  t.is(first.length, 1)
  t.is(f.sends.length, 2)
  await write(f, 1, { ok: false, error: 'late' })
  t.is(f.sends.length, 3)
})

test('9 host write failure is terminal without retry or timer', async (t) => {
  const f = fixture()
  const results = commit(f, frame())
  await write(f, 0, { ok: false, error: 'gatt' })
  t.is(results[0].code, 'HOST_WRITE_FAILED')
  t.is(f.sends.length, 1)
  t.is(f.timers.length, 0)
})

test('10 stale promise settlements cannot affect the active delivery', async (t) => {
  const f = fixture()
  const first = commit(f, frame(1, false))
  const second = commit(f, frame(2))
  await write(f, 0)
  t.is(first.length, 1)
  await write(f, 1)
  f.sends[0].write.resolve({ ok: false })
  await settle()
  t.is(second.length, 0)
  t.is(f.timers.length, 1)
})

test('11 disconnect fails active and queued once and invalidates timer', async (t) => {
  for (const afterWrite of [false, true]) {
    const f = fixture()
    const active = commit(f, frame(1))
    const queued = commit(f, frame(2))
    if (afterWrite) await write(f, 0)
    f.delivery.disconnect(new Error('gone'))
    f.delivery.disconnect()
    t.is(active.length, 1)
    t.is(queued.length, 1)
    t.is(active[0].code, 'BLE_DISCONNECTED')
    t.is(queued[0].code, 'BLE_DISCONNECTED')
    if (afterWrite) t.ok(f.timers[0].cleared)
  }
})

test('12 destroy is idempotent and releases reservations', (t) => {
  const f = fixture()
  const active = commit(f, frame(1))
  const queued = commit(f, frame(2))
  f.delivery.reserve()
  f.delivery.destroy()
  f.delivery.destroy()
  t.is(active.length, 1)
  t.is(queued.length, 1)
  t.is(active[0].code, 'BLE_SHUTDOWN')
  t.is(f.delivery.size, 0)
  t.is(f.delivery.reserve(), null)
})

test('13 stale ACK for frame A does not complete frame B', async (t) => {
  const f = fixture()
  commit(f, frame(1))
  const second = commit(f, frame(2))
  await write(f, 0)
  f.delivery.receiveFrame(response(frame(1)))
  await write(f, 1)
  t.not(f.delivery.receiveFrame(response(frame(1))))
  t.is(second.length, 0)
})

test('14 duplicate ACK completes once and is not consumed twice', async (t) => {
  const f = fixture()
  const results = commit(f, frame())
  await write(f, 0)
  const ack = response(frame())
  t.ok(f.delivery.receiveFrame(ack))
  t.not(f.delivery.receiveFrame(ack))
  t.is(results.length, 1)
})

test('15 unrelated and wrong-hop responses are ignored', async (t) => {
  const f = fixture()
  const sent = frame()
  const results = commit(f, sent)
  await write(f, 0)
  const cases = [
    response(sent, { relatedSource: OTHER }),
    response(sent, { relatedMessage: Buffer.alloc(8, 4) }),
    response(sent, { sourceId: OTHER }),
    response(sent, { destinationId: OTHER })
  ]
  for (const candidate of cases) t.not(f.delivery.receiveFrame(candidate))
  t.is(results.length, 0)
})

test('16 ACK during retry write succeeds then drains before FIFO progress', async (t) => {
  const f = fixture()
  const first = commit(f, frame(1))
  commit(f, frame(2, false))
  await write(f, 0)
  f.timers[0].callback()
  t.ok(f.delivery.receiveFrame(response(frame(1))))
  t.ok(first[0].ok)
  t.is(f.sends.length, 2)
  await write(f, 1, { ok: false, error: 'late failure' })
  t.ok(first[0].ok)
  t.is(f.sends.length, 3)
})

test('17 stale timer callbacks lose response-first and timeout-first races', async (t) => {
  const responseFirst = fixture()
  const a = commit(responseFirst, frame())
  await write(responseFirst, 0)
  const oldA = responseFirst.timers[0].callback
  responseFirst.delivery.receiveFrame(response(frame()))
  oldA()
  t.is(responseFirst.sends.length, 1)
  t.is(a.length, 1)

  const timeoutFirst = fixture()
  const b = commit(timeoutFirst, frame())
  await write(timeoutFirst, 0)
  const oldB = timeoutFirst.timers[0].callback
  oldB()
  t.is(timeoutFirst.sends.length, 2)
  t.ok(timeoutFirst.delivery.receiveFrame(response(frame())))
  oldB()
  t.is(b.length, 1)
  t.is(timeoutFirst.sends.length, 2)
})

test('18 callback exceptions do not stop queue progress', async (t) => {
  const f = fixture()
  const firstSlot = f.delivery.reserve()
  f.delivery.commit(firstSlot, frame(1, false), () => {
    throw new Error('callback failed')
  })
  const second = commit(f, frame(2, false))
  await write(f, 0)
  t.is(f.sends.length, 2)
  await write(f, 1)
  t.ok(second[0].ok)
})

test('reservation validation failures release capacity and reject reuse', (t) => {
  const f = fixture({ capacity: 1 })
  const reservation = f.delivery.reserve()
  t.exception(() => f.delivery.commit(reservation, Buffer.alloc(1), () => {}))
  t.ok(f.delivery.reserve())
  const other = fixture()
  const slot = other.delivery.reserve()
  other.delivery.cancel(slot)
  t.exception(() => other.delivery.cancel(slot), BleDeliveryError)
})

test('constructor rejects the zero Oma ID and commits identify disconnect state', (t) => {
  try {
    new BleDelivery({ localOmaId: Buffer.alloc(16), sendPhysical() {} })
    t.fail('zero Oma ID was accepted')
  } catch (error) {
    t.ok(error.message.includes('nonzero'))
  }
  const f = fixture()
  const slot = f.delivery.reserve()
  f.delivery.disconnect()
  try {
    f.delivery.commit(slot, frame(), () => {})
    t.fail('commit after disconnect was accepted')
  } catch (error) {
    t.is(error.code, 'BLE_DISCONNECTED')
  }
})

test('synchronous throw and rejected send map to SEND_FAILED', async (t) => {
  const thrown = []
  const a = new BleDelivery({
    localOmaId: LOCAL,
    sendPhysical() {
      throw new Error('sync')
    }
  })
  const slot = a.reserve()
  a.commit(slot, frame(), (result) => thrown.push(result))
  t.is(thrown[0].code, 'SEND_FAILED')

  const f = fixture()
  const rejected = commit(f, frame())
  f.sends[0].write.reject(new Error('async'))
  await settle()
  t.is(rejected[0].code, 'SEND_FAILED')
})
