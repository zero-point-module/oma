const { test } = require('brittle')
const {
  cancelPearSend,
  commitPearSend,
  createPearChannel,
  reservePearSend
} = require('../lib/pear-channel')
const { encodeFrame } = require('../lib/protocol-codec')
const {
  ACK_STATUSES,
  CAPACITIES,
  ERROR_CODES,
  FLAGS,
  MESSAGE_TYPES
} = require('../lib/protocol-constants')

function timers() {
  let next = 0
  const pending = new Map()
  return {
    setTimer(fn, delay) {
      pending.set(++next, { fn, delay })
      return next
    },
    clearTimer(id) {
      pending.delete(id)
    },
    fire(id = pending.keys().next().value) {
      const timer = pending.get(id)
      pending.delete(id)
      timer.fn()
    },
    pending
  }
}

function frame({
  type = MESSAGE_TYPES.INTERACTION_REQUEST,
  flags = FLAGS.ACK_REQUIRED,
  id = 1
} = {}) {
  return encodeFrame({
    type,
    flags,
    messageId: Buffer.alloc(8, id),
    sourceId: Buffer.alloc(16, 1),
    destinationId: Buffer.alloc(16, type === MESSAGE_TYPES.HELLO ? 0 : 2),
    payload:
      type === MESSAGE_TYPES.INTERACTION_REQUEST
        ? { interactionType: 1 }
        : {
            role: 1,
            firmwareMajor: 1,
            firmwareMinor: 0,
            firmwarePatch: 0,
            stateSchema: 1,
            capabilityFlags: 0
          }
  })
}

function response(original, type, value) {
  return encodeFrame({
    type,
    flags: FLAGS.RESPONSE,
    messageId: Buffer.alloc(8, 9),
    sourceId: Buffer.alloc(16, 2),
    destinationId: Buffer.alloc(16, 1),
    payload:
      type === MESSAGE_TYPES.ACK
        ? {
            acknowledgedSourceId: original.subarray(13, 29),
            acknowledgedMessageId: original.subarray(5, 13),
            status: value
          }
        : {
            relatedSourceId: original.subarray(13, 29),
            relatedMessageId: original.subarray(5, 13),
            errorCode: value,
            detail: 'remote'
          }
  })
}

function fixture(options = {}) {
  let spec
  const sent = []
  const channel = {
    closes: 0,
    messages: [
      {
        send(bytes) {
          sent.push(Buffer.from(bytes))
          if (options.sendError) throw options.sendError
        }
      }
    ],
    close() {
      this.closes++
    }
  }
  const mux = {
    createChannel(value) {
      spec = value
      return channel
    }
  }
  const seen = []
  createPearChannel({
    mux,
    localHandshake: { publisher: true },
    worldKey: Buffer.alloc(32, 1),
    onFrame: (bytes, raw) => seen.push({ bytes, raw }),
    setTimer: options.clock?.setTimer,
    clearTimer: options.clock?.clearTimer,
    ackTimeout: options.ackTimeout
  })
  return {
    channel,
    sent,
    seen,
    get spec() {
      return spec
    }
  }
}

function commit(channel, bytes, completed) {
  const reservation = reservePearSend(channel)
  if (!reservation) return null
  commitPearSend(reservation, bytes, (result) => completed.push(result))
  return reservation
}

test('Pear send consumes matching same-channel ACK and ERROR', (t) => {
  for (const status of [ACK_STATUSES.RECEIVED, ACK_STATUSES.IGNORED_DUPLICATE]) {
    const clock = timers()
    const f = fixture({ clock })
    const original = frame({ id: status + 1 })
    const completed = []
    commit(f.channel, original, completed)
    f.spec.messages[0].onmessage(response(original, MESSAGE_TYPES.ACK, status), f.channel)
    t.is(completed.length, 1)
    t.ok(completed[0].ok)
    t.is(f.seen.length, 0)
    t.is(clock.pending.size, 0)
  }

  const clock = timers()
  const f = fixture({ clock })
  const original = frame()
  const completed = []
  commit(f.channel, original, completed)
  f.spec.messages[0].onmessage(
    response(original, MESSAGE_TYPES.ERROR, ERROR_CODES.QUEUE_FULL),
    f.channel
  )
  t.is(completed.length, 1)
  t.is(completed[0].code, ERROR_CODES.QUEUE_FULL)
  t.is(f.seen.length, 0)
})

test('Pear ACK timeout retries unchanged bytes once then fails once', (t) => {
  const clock = timers()
  const f = fixture({ clock })
  const original = frame()
  const completed = []
  commit(f.channel, original, completed)
  t.is(f.sent.length, 1)
  t.is(clock.pending.values().next().value.delay, 5000)
  original.fill(0)
  clock.fire()
  t.is(f.sent.length, 2)
  t.alike(f.sent[1], f.sent[0])
  clock.fire()
  t.is(completed.length, 1)
  t.is(completed[0].code, 'ACK_TIMEOUT')
  t.is(reservePearSend(f.channel) !== null, true)
})

test('Pear close fails all sends, releases reservations, and stale callbacks do nothing', (t) => {
  const clock = timers()
  const f = fixture({ clock })
  const originals = [frame({ id: 1 }), frame({ id: 2 })]
  const completed = []
  for (const original of originals) commit(f.channel, original, completed)
  reservePearSend(f.channel)
  const stale = [...clock.pending.values()].map(({ fn }) => fn)
  f.spec.onclose()
  t.is(completed.length, 2)
  t.ok(completed.every((result) => result.code === 'CHANNEL_CLOSED'))
  t.is(reservePearSend(f.channel), null)
  for (const fn of stale) fn()
  for (const original of originals) {
    f.spec.messages[0].onmessage(response(original, MESSAGE_TYPES.ACK, 0), f.channel)
  }
  t.is(completed.length, 2)
})

test('Pear responses are owned by the exact raw channel', (t) => {
  const one = fixture({ clock: timers() })
  const two = fixture({ clock: timers() })
  const original = frame()
  const completed = []
  commit(one.channel, original, completed)
  two.spec.messages[0].onmessage(response(original, MESSAGE_TYPES.ACK, 0), two.channel)
  t.is(completed.length, 0)
  t.is(two.seen.length, 1)
  one.spec.messages[0].onmessage(response(original, MESSAGE_TYPES.ACK, 0), one.channel)
  t.is(completed.length, 1)
  t.is(one.seen.length, 0)
})

test('Pear capacity counts reservations and ACK-pending sends', (t) => {
  const f = fixture({ clock: timers() })
  const reservations = Array.from({ length: CAPACITIES.PEAR_CHANNEL_QUEUE }, () =>
    reservePearSend(f.channel)
  )
  t.ok(reservations.every(Boolean))
  t.is(reservePearSend(f.channel), null)
  cancelPearSend(reservations.pop())
  const replacement = reservePearSend(f.channel)
  t.ok(replacement)
  const completed = []
  commitPearSend(replacement, frame(), (result) => completed.push(result))
  t.is(reservePearSend(f.channel), null)
  t.exception(() => cancelPearSend(replacement), /reservation/i)
  f.spec.messages[0].onmessage(
    response(frame(), MESSAGE_TYPES.ERROR, ERROR_CODES.QUEUE_FULL),
    f.channel
  )
  t.is(completed[0].code, ERROR_CODES.QUEUE_FULL)
  t.ok(reservePearSend(f.channel))
})

test('Pear commit validates before ownership transfer and catches send/callback errors', (t) => {
  const bad = fixture()
  const reservation = reservePearSend(bad.channel)
  t.exception(() => commitPearSend(reservation, Buffer.alloc(1), () => {}), /length/i)
  t.ok(reservePearSend(bad.channel))

  const sendFailure = fixture({ sendError: new Error('boom') })
  const results = []
  commit(sendFailure.channel, frame(), results)
  t.is(results.length, 1)
  t.is(results[0].code, 'SEND_FAILED')

  const callbacks = fixture({ clock: timers() })
  const second = []
  commit(callbacks.channel, frame({ id: 3 }), () => {
    throw new Error('callback')
  })
  commit(callbacks.channel, frame({ id: 4 }), second)
  callbacks.spec.messages[0].onmessage(
    response(frame({ id: 3 }), MESSAGE_TYPES.ACK, 0),
    callbacks.channel
  )
  callbacks.spec.messages[0].onmessage(
    response(frame({ id: 4 }), MESSAGE_TYPES.ACK, 0),
    callbacks.channel
  )
  t.is(second.length, 1)
})

test('no-ACK send completes synchronously and stale or wrong references pass to onFrame', (t) => {
  const f = fixture({ clock: timers() })
  const completed = []
  commit(f.channel, frame({ type: MESSAGE_TYPES.HELLO, flags: 0 }), completed)
  t.ok(completed[0].ok)

  const original = frame()
  commit(f.channel, original, completed)
  f.spec.messages[0].onmessage(response(frame({ id: 8 }), MESSAGE_TYPES.ACK, 0), f.channel)
  t.is(completed.length, 1)
  t.is(f.seen.length, 1)
  f.spec.messages[0].onmessage(
    response(original, MESSAGE_TYPES.ACK, ACK_STATUSES.APPLIED),
    f.channel
  )
  t.is(completed.length, 1)
  t.is(f.seen.length, 2)
})
