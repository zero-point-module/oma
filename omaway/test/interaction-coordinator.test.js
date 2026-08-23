const { test } = require('brittle')
const { InteractionCoordinator } = require('../lib/interaction-coordinator')
const {
  createAckFrame,
  createErrorFrame,
  createInteractionResultFrame
} = require('../lib/frame-factory')
const { encodeFrame, decodeFrame } = require('../lib/protocol-codec')
const {
  CAPACITIES,
  DECISIONS,
  ERROR_CODES,
  FLAGS,
  MESSAGE_TYPES,
  RESULTS
} = require('../lib/protocol-constants')

const id = (n, size = 16) => Buffer.alloc(size, n)
const gateway = id(0)
const keyOf = (frame) => `${frame.sourceId.toString('hex')}:${frame.messageId.toString('hex')}`
const interactionOf = (frame) => keyOf(frame)

function request(source, destination, message = 9) {
  return encodeFrame({
    type: MESSAGE_TYPES.INTERACTION_REQUEST,
    flags: FLAGS.ACK_REQUIRED,
    messageId: id(message, 8),
    sourceId: source,
    destinationId: destination,
    payload: { interactionType: 1 }
  })
}
function decision(local, req, value = DECISIONS.ACCEPT, message = 30) {
  return encodeFrame({
    type: MESSAGE_TYPES.INTERACTION_DECISION,
    flags: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
    messageId: id(message, 8),
    sourceId: local,
    destinationId: gateway,
    payload: {
      requestSourceId: req.sourceId,
      requestMessageId: req.messageId,
      decision: value
    }
  })
}
function result(req, value = RESULTS.ACCEPTED, message = 40) {
  return createInteractionResultFrame({
    messageId: id(message, 8),
    sourceId: req.destinationId,
    destinationId: req.sourceId,
    requestSourceId: req.sourceId,
    requestMessageId: req.messageId,
    result: value
  })
}
function fakeClock() {
  let now = 0
  let sequence = 0
  const timers = []
  const api = {
    timers,
    setTimer(fn, delay) {
      const timer = { fn, at: now + delay, sequence: sequence++, cancelled: false, ran: false }
      timers.push(timer)
      return timer
    },
    clearTimer(timer) {
      timer.cancelled = true
    },
    advance(ms) {
      now += ms
      for (;;) {
        const next = timers
          .filter((x) => !x.cancelled && !x.ran && x.at <= now)
          .sort((a, b) => a.at - b.at || a.sequence - b.sequence)[0]
        if (!next) break
        next.ran = true
        next.fn()
      }
    },
    runNext() {
      const next = timers
        .filter((x) => !x.cancelled && !x.ran)
        .sort((a, b) => a.at - b.at || a.sequence - b.sequence)[0]
      if (!next) return false
      now = next.at
      next.ran = true
      next.fn()
      return true
    },
    pendingCount() {
      return timers.filter((x) => !x.cancelled && !x.ran).length
    }
  }
  return api
}
function harness(options = {}) {
  const local = options.local || id(1)
  const remote = options.remote || id(2)
  const channel = options.channel || { name: 'route' }
  const clock = fakeClock()
  const events = []
  const ble = { capacity: options.bleCapacity ?? Infinity, active: 0, commits: [], cancels: [] }
  const pear = { capacity: options.pearCapacity ?? Infinity, active: 0, commits: [], cancels: [] }
  let tokenId = 0
  const reserve = (side, owner) => {
    events.push(`reserve-${side === ble ? 'ble' : 'pear'}`)
    if (side.active >= side.capacity) return null
    const token = { id: ++tokenId, side, owner, state: 'reserved' }
    side.active++
    return token
  }
  const cancel = (side, token) => {
    if (!token || token.side !== side || token.state !== 'reserved') {
      throw new Error('double cancel')
    }
    token.state = 'cancelled'
    side.active--
    side.cancels.push(token)
    events.push(`cancel-${side === ble ? 'ble' : 'pear'}`)
  }
  const commit = (side, token, bytes, callback) => {
    if (!token || token.side !== side || token.state !== 'reserved') throw new Error('bad commit')
    token.state = 'committed'
    const delivery = {
      token,
      bytes: Buffer.from(bytes),
      frame: decodeFrame(bytes),
      callback,
      settled: false
    }
    side.commits.push(delivery)
    events.push(`commit-${side === ble ? 'ble' : 'pear'}-${delivery.frame.type}`)
    return delivery
  }
  const settle = (side, index, value) => {
    const delivery = side.commits[index]
    if (!delivery || delivery.settled) throw new Error('bad settlement')
    delivery.settled = true
    delivery.token.state = 'settled'
    side.active--
    delivery.callback(value)
  }
  let nextMessage = 60
  const duplicates = new Map()
  const appended = []
  const audits = []
  const coordinator = new InteractionCoordinator({
    localOmaId: local,
    publisher: options.publisher === true,
    duplicates,
    messageIds: { next: () => id(nextMessage++, 8) },
    bleDelivery: {
      reserve: () => reserve(ble),
      cancel: (x) => cancel(ble, x),
      commit: (x, bytes, cb) => commit(ble, x, bytes, cb)
    },
    reservePearSend: (owner) => reserve(pear, owner),
    cancelPearSend: (x) => cancel(pear, x),
    commitPearSend: (x, bytes, cb) => commit(pear, x, bytes, cb),
    createAckFrame,
    createErrorFrame,
    createInteractionResultFrame,
    appendAcceptedResult:
      options.appendAcceptedResult || ((bytes) => appended.push(Buffer.from(bytes))),
    setTimer: clock.setTimer,
    clearTimer: clock.clearTimer,
    decisionTimeout: 15000,
    resultWatchdog: 30000,
    onStatus: options.onStatus,
    onAuditError: (error) => audits.push(error)
  })
  const route = { omaId: remote.toString('hex'), channel }
  return {
    local,
    remote,
    channel,
    route,
    clock,
    events,
    ble,
    pear,
    duplicates,
    appended,
    audits,
    coordinator,
    settleBle: (index, value) => settle(ble, index, value),
    settlePear: (index, value) => settle(pear, index, value),
    setBleCapacity: (n) => (ble.capacity = n),
    setPearCapacity: (n) => (pear.capacity = n)
  }
}
function receiveSource(h, message = 9) {
  const canonical = request(h.local, h.remote, message)
  const frame = decodeFrame(canonical)
  return {
    canonical,
    frame,
    key: keyOf(frame),
    response: h.coordinator.receiveLocalRequest({
      canonical,
      frame,
      key: keyOf(frame),
      route: h.route
    })
  }
}
function receiveDestination(h, message = 9) {
  const canonical = request(h.remote, h.local, message)
  const frame = decodeFrame(canonical)
  const route = { omaId: h.remote.toString('hex'), channel: h.channel }
  return {
    canonical,
    frame,
    key: keyOf(frame),
    response: h.coordinator.receiveRemoteRequest({
      canonical,
      frame,
      key: keyOf(frame),
      route,
      channel: h.channel
    })
  }
}
function deliverDestinationRequest(h, message = 9) {
  const x = receiveDestination(h, message)
  h.settleBle(0, { ok: true })
  return x
}
function deliverSourceRequest(h, message = 9) {
  const x = receiveSource(h, message)
  h.settlePear(0, { ok: true })
  return x
}
function record(h, req) {
  return h.coordinator.records.get(interactionOf(req.frame))
}
function decoded(side, type) {
  return side.commits.filter((x) => x.frame.type === type).map((x) => x.frame)
}
function noThrow(t, fn, message) {
  try {
    fn()
    t.pass(message)
  } catch (error) {
    t.fail(`${message}: ${error.message}`)
  }
}

// Ownership and hard record bound.
test('source and destination reserve all outputs before positive ACK and commit in required order', (t) => {
  const source = harness()
  const s = receiveSource(source)
  t.is(s.response.status, 'ACCEPTED')
  t.alike(source.events.slice(0, 4), [
    'reserve-pear',
    'reserve-ble',
    `commit-pear-${MESSAGE_TYPES.INTERACTION_REQUEST}`,
    `commit-ble-${MESSAGE_TYPES.ACK}`
  ])
  t.ok(source.duplicates.has(s.key))

  const destination = harness()
  const d = receiveDestination(destination)
  t.is(d.response.status, 'ACCEPTED')
  t.alike(destination.events.slice(0, 4), [
    'reserve-ble',
    'reserve-pear',
    `commit-ble-${MESSAGE_TYPES.INTERACTION_REQUEST}`,
    `commit-pear-${MESSAGE_TYPES.ACK}`
  ])
  t.ok(destination.duplicates.has(d.key))
})

test('32 records reject record 33 without key and terminal completion releases capacity', (t) => {
  const h = harness()
  const requests = []
  for (let i = 1; i <= CAPACITIES.OMAWAY_PENDING_INTERACTIONS; i++) {
    requests.push(receiveSource(h, i))
  }
  t.is(h.coordinator.getPendingCount(), 32)
  const rejectedRequest = request(h.local, h.remote, 33)
  const rejectedFrame = decodeFrame(rejectedRequest)
  const rejectedKey = keyOf(rejectedFrame)
  const rejected = h.coordinator.receiveLocalRequest({
    canonical: rejectedRequest,
    frame: rejectedFrame,
    key: rejectedKey,
    route: h.route
  })
  t.is(rejected.errorCode, ERROR_CODES.QUEUE_FULL)
  t.absent(h.duplicates.has(rejectedKey))
  h.settlePear(0, { code: ERROR_CODES.INVALID_STATE })
  // Index 32 is the record-33 QUEUE_FULL response; index 33 is the
  // retained source error for the completed first record.
  h.settleBle(33, { ok: true })
  t.is(h.coordinator.getPendingCount(), 31)
  const retry = receiveSource(h, 33)
  t.is(retry.response.status, 'ACCEPTED')
  t.is(h.coordinator.getPendingCount(), 32)
})

// Source route ACK, retained failures, and source-result races.
test('route ACK starts exactly one watchdog; Pear ERROR, close and timeout retain one source error', (t) => {
  const success = harness()
  const s = receiveSource(success)
  success.settlePear(0, { ok: true })
  t.is(record(success, s).state, 'WAITING_FOR_RESULT')
  t.is(success.clock.pendingCount(), 1)
  success.coordinator.onRouteClosed({})
  t.is(success.clock.pendingCount(), 1)

  for (const scenario of ['ERROR', 'CLOSE', 'TIMEOUT']) {
    const h = harness({ bleCapacity: 1 })
    const x = receiveSource(h)
    if (scenario === 'ERROR') h.settlePear(0, { code: ERROR_CODES.INVALID_STATE })
    if (scenario === 'CLOSE') h.coordinator.onRouteClosed(h.channel)
    if (scenario === 'TIMEOUT') h.settlePear(0, { code: 'ACK_TIMEOUT' })
    const r = record(h, x)
    t.is(r.state, 'DELIVERING_SOURCE_ERROR')
    t.ok(r.retainedSourceError)
    t.is(decoded(h.ble, MESSAGE_TYPES.INTERACTION_RESULT).length, 0)
    const before = r.retainedSourceError
    if (scenario === 'CLOSE') h.settlePear(0, { ok: true })
    h.coordinator.onRouteClosed(h.channel)
    h.coordinator.onBleCapacity()
    t.is(r.retainedSourceError, before)
    t.is(h.clock.pendingCount(), 0)
  }
})

test('retained source error survives BLE full, retries exact bytes, and disconnect/shutdown remove it', async (t) => {
  const h = harness({ bleCapacity: 1 })
  const x = receiveSource(h)
  h.settlePear(0, { code: ERROR_CODES.INVALID_STATE })
  const retained = Buffer.from(record(h, x).retainedSourceError)
  t.is(decoded(h.ble, MESSAGE_TYPES.ERROR).length, 0)
  h.settleBle(0, { ok: true })
  t.is(decoded(h.ble, MESSAGE_TYPES.ERROR).length, 1)
  t.alike(h.ble.commits[1].bytes, retained)
  h.settleBle(1, { code: 'ACK_TIMEOUT' })
  t.is(h.coordinator.getPendingCount(), 0)

  for (const action of ['disconnectBle', 'shutdown']) {
    const q = harness({ bleCapacity: 1 })
    receiveSource(q)
    q.settlePear(0, { code: ERROR_CODES.INVALID_STATE })
    await q.coordinator[action]()
    t.is(q.coordinator.getPendingCount(), 0)
    q.settleBle(0, { ok: true })
    q.coordinator.onBleCapacity()
    t.is(decoded(q.ble, MESSAGE_TYPES.ERROR).length, 0)
  }
})

test('remote result reserves BLE and same-channel Pear ACK before CAS/key and exact retry works', (t) => {
  const h = harness({ bleCapacity: 1 })
  const req = deliverSourceRequest(h)
  const bytes = result(req.frame)
  const frame = decodeFrame(bytes)
  const key = keyOf(frame)
  const first = h.coordinator.receiveRemoteResult({
    canonical: bytes,
    frame,
    key,
    route: h.route,
    channel: h.channel
  })
  t.is(first.errorCode, ERROR_CODES.QUEUE_FULL)
  t.absent(h.duplicates.has(key))
  t.is(record(h, req).state, 'WAITING_FOR_RESULT')
  t.is(decoded(h.pear, MESSAGE_TYPES.ACK).length, 0)
  h.settleBle(0, { ok: true })
  const second = h.coordinator.receiveRemoteResult({
    canonical: bytes,
    frame,
    key,
    route: h.route,
    channel: h.channel
  })
  t.is(second.status, 'ACCEPTED')
  t.ok(h.duplicates.has(key))
  const ack = h.pear.commits.find((x) => x.frame.type === MESSAGE_TYPES.ACK)
  t.is(ack.token.owner, h.channel)
  t.is(ack.frame.type, MESSAGE_TYPES.ACK)
})

test('source result local ACK, ERROR, disconnect and final timeout each complete exactly once', (t) => {
  for (const outcome of [
    { ok: true },
    { code: ERROR_CODES.INVALID_STATE },
    { code: 'BLE_DISCONNECTED' },
    { code: 'ACK_TIMEOUT' }
  ]) {
    const h = harness()
    const req = deliverSourceRequest(h)
    const bytes = result(req.frame)
    const frame = decodeFrame(bytes)
    h.coordinator.receiveRemoteResult({
      canonical: bytes,
      frame,
      key: keyOf(frame),
      route: h.route,
      channel: h.channel
    })
    h.settleBle(1, outcome)
    t.is(h.coordinator.getPendingCount(), 0)
    const before = h.duplicates.size
    noThrow(t, () => h.coordinator.onRouteClosed(h.channel), 'late route close is inert')
    h.clock.advance(30000)
    t.is(h.duplicates.size, before)
  }
})

test('result-vs-watchdog races have one winner and losing result never commits key or ACK', (t) => {
  const resultWins = harness()
  const req1 = deliverSourceRequest(resultWins)
  resultWins.clock.advance(29999)
  const bytes1 = result(req1.frame)
  const frame1 = decodeFrame(bytes1)
  resultWins.coordinator.receiveRemoteResult({
    canonical: bytes1,
    frame: frame1,
    key: keyOf(frame1),
    route: resultWins.route,
    channel: resultWins.channel
  })
  resultWins.clock.advance(1)
  t.is(record(resultWins, req1).state, 'DELIVERING_RESULT_LOCAL')

  const watchdogWins = harness()
  const req2 = deliverSourceRequest(watchdogWins)
  watchdogWins.clock.advance(30000)
  const bytes2 = result(req2.frame)
  const frame2 = decodeFrame(bytes2)
  const loser = watchdogWins.coordinator.receiveRemoteResult({
    canonical: bytes2,
    frame: frame2,
    key: keyOf(frame2),
    route: watchdogWins.route,
    channel: watchdogWins.channel
  })
  t.is(loser.errorCode, ERROR_CODES.INVALID_STATE)
  t.absent(watchdogWins.duplicates.has(keyOf(frame2)))
  t.is(decoded(watchdogWins.pear, MESSAGE_TYPES.ACK).length, 0)
  t.is(record(watchdogWins, req2).terminalCause, 'WATCHDOG')
})

test('route close while waiting for result retains DESTINATION_UNAVAILABLE and late result is inert', (t) => {
  const h = harness({ bleCapacity: 1 })
  const req = deliverSourceRequest(h)
  h.coordinator.onRouteClosed(h.channel)
  const error = decodeFrame(record(h, req).retainedSourceError)
  t.is(error.payload.errorCode, ERROR_CODES.DESTINATION_UNAVAILABLE)
  const bytes = result(req.frame)
  const frame = decodeFrame(bytes)
  const response = h.coordinator.receiveRemoteResult({
    canonical: bytes,
    frame,
    key: keyOf(frame),
    route: h.route,
    channel: h.channel
  })
  t.is(response.errorCode, ERROR_CODES.INVALID_STATE)
  t.absent(h.duplicates.has(keyOf(frame)))
  t.is(decoded(h.pear, MESSAGE_TYPES.ACK).length, 0)
})

// Destination request, decisions, retained terminal frames and completion.
test('destination request BLE success/failure and route close during pre-decision states settle correctly', async (t) => {
  const success = harness()
  const s = receiveDestination(success)
  success.settleBle(0, { ok: true })
  t.is(record(success, s).state, 'WAITING_FOR_DECISION')
  t.is(success.clock.pendingCount(), 1)

  for (const outcome of [
    { code: ERROR_CODES.INVALID_STATE, result: RESULTS.FAILED },
    { code: 'ACK_TIMEOUT', result: RESULTS.FAILED },
    { code: 'BLE_DISCONNECTED', result: RESULTS.UNAVAILABLE }
  ]) {
    const h = harness()
    const x = receiveDestination(h)
    h.settleBle(0, outcome)
    t.is(record(h, x).terminalResult, outcome.result)
    t.is(record(h, x).state, 'DELIVERING_RESULTS')
    t.is(h.clock.pendingCount(), 0)
  }

  for (const acked of [false, true]) {
    const h = harness()
    const x = receiveDestination(h)
    if (acked) h.settleBle(0, { ok: true })
    h.coordinator.onRouteClosed(h.channel)
    const r = record(h, x)
    t.is(r.routeUsable, false)
    await h.coordinator.disconnectBle()
    t.is(r.terminalResult, RESULTS.UNAVAILABLE)
    t.is(r.terminalLegs.remote, 'UNUSABLE_CHANNEL')
  }
})

test('decision queue full leaves timer/key untouched and exact retry creates one pair', (t) => {
  const h = harness({ bleCapacity: 1 })
  const req = deliverDestinationRequest(h)
  const bytes = decision(h.local, req.frame)
  const frame = decodeFrame(bytes)
  const key = keyOf(frame)
  const first = h.coordinator.receiveLocalDecision({ canonical: bytes, frame, key })
  t.is(first.errorCode, ERROR_CODES.QUEUE_FULL)
  t.absent(h.duplicates.has(key))
  t.is(h.clock.pendingCount(), 1)
  h.settlePear(0, { ok: true })
  h.setBleCapacity(3)
  const second = h.coordinator.receiveLocalDecision({ canonical: bytes, frame, key })
  t.is(second.status, 'ACCEPTED')
  t.ok(h.duplicates.has(key))
  t.is(decoded(h.ble, MESSAGE_TYPES.INTERACTION_RESULT).length, 1)
  t.is(decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT).length, 1)
})

test('decision-vs-timeout both orientations select once; timeout winner sends no ACK or key', (t) => {
  const decisionWins = harness()
  const req1 = deliverDestinationRequest(decisionWins)
  decisionWins.clock.advance(14999)
  const bytes1 = decision(decisionWins.local, req1.frame)
  const frame1 = decodeFrame(bytes1)
  decisionWins.coordinator.receiveLocalDecision({
    canonical: bytes1,
    frame: frame1,
    key: keyOf(frame1)
  })
  decisionWins.clock.advance(1)
  t.is(record(decisionWins, req1).terminalResult, RESULTS.ACCEPTED)

  const timeoutWins = harness()
  const req2 = deliverDestinationRequest(timeoutWins)
  timeoutWins.clock.advance(15000)
  const bytes2 = decision(timeoutWins.local, req2.frame)
  const frame2 = decodeFrame(bytes2)
  const ackCount = decoded(timeoutWins.ble, MESSAGE_TYPES.ACK).length
  const response = timeoutWins.coordinator.receiveLocalDecision({
    canonical: bytes2,
    frame: frame2,
    key: keyOf(frame2)
  })
  t.is(response.errorCode, ERROR_CODES.INVALID_STATE)
  t.is(record(timeoutWins, req2).terminalResult, RESULTS.TIMEOUT)
  t.absent(timeoutWins.duplicates.has(keyOf(frame2)))
  t.is(decoded(timeoutWins.ble, MESSAGE_TYPES.ACK).length, ackCount)
})

test('late and duplicate decisions create no second result pair or duplicate-key commit', (t) => {
  const h = harness()
  const req = deliverDestinationRequest(h)
  const firstBytes = decision(h.local, req.frame, DECISIONS.ACCEPT, 30)
  const firstFrame = decodeFrame(firstBytes)
  h.coordinator.receiveLocalDecision({
    canonical: firstBytes,
    frame: firstFrame,
    key: keyOf(firstFrame)
  })
  const pairCount =
    decoded(h.ble, MESSAGE_TYPES.INTERACTION_RESULT).length +
    decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT).length
  const duplicate = h.coordinator.receiveLocalDecision({
    canonical: firstBytes,
    frame: firstFrame,
    key: keyOf(firstFrame)
  })
  t.is(duplicate.status, 'IGNORED_DUPLICATE')
  t.is(
    decoded(h.ble, MESSAGE_TYPES.INTERACTION_RESULT).length +
      decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT).length,
    pairCount
  )

  const lateBytes = decision(h.local, req.frame, DECISIONS.REJECT, 31)
  const lateFrame = decodeFrame(lateBytes)
  const late = h.coordinator.receiveLocalDecision({
    canonical: lateBytes,
    frame: lateFrame,
    key: keyOf(lateFrame)
  })
  t.is(late.errorCode, ERROR_CODES.INVALID_STATE)
  t.absent(h.duplicates.has(keyOf(lateFrame)))
})

test('timeout retains exact local and remote results under pressure and capacity pumps each once', (t) => {
  const h = harness({ bleCapacity: 1, pearCapacity: 1 })
  const req = deliverDestinationRequest(h)
  h.setBleCapacity(0)
  h.clock.advance(15000)
  const r = record(h, req)
  const local = Buffer.from(r.resultToDestinationFrame)
  const remote = Buffer.from(r.resultToSourceFrame)
  t.ok(r.pendingIntents.destinationResultBle)
  t.ok(r.pendingIntents.destinationResultPear)
  h.settlePear(0, { ok: true })
  h.coordinator.onPearCapacity(h.channel)
  t.alike(decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT)[0] && h.pear.commits[1].bytes, remote)
  h.setBleCapacity(1)
  h.coordinator.onBleCapacity()
  t.alike(h.ble.commits[1].bytes, local)
  t.is(record(h, req).terminalResult, RESULTS.TIMEOUT)
})

test('destination result pair has exact fields and record waits for both independent legs', (t) => {
  for (const remoteOutcome of [
    { ok: true },
    { code: ERROR_CODES.INVALID_STATE },
    { code: 'ACK_TIMEOUT' },
    { code: 'CHANNEL_CLOSED' }
  ]) {
    const h = harness()
    const req = deliverDestinationRequest(h)
    const bytes = decision(h.local, req.frame)
    const frame = decodeFrame(bytes)
    h.coordinator.receiveLocalDecision({ canonical: bytes, frame, key: keyOf(frame) })
    const localResult = decoded(h.ble, MESSAGE_TYPES.INTERACTION_RESULT)[0]
    const remoteResult = decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT)[0]
    t.ok(localResult.sourceId.equals(h.local))
    t.ok(localResult.destinationId.equals(h.local))
    t.ok(remoteResult.sourceId.equals(h.local))
    t.ok(remoteResult.destinationId.equals(h.remote))
    t.ok(localResult.payload.requestSourceId.equals(h.remote))
    t.ok(remoteResult.payload.requestMessageId.equals(req.frame.messageId))
    t.absent(localResult.messageId.equals(remoteResult.messageId))
    h.settlePear(1, remoteOutcome)
    t.is(h.coordinator.getPendingCount(), 1)
    t.is(record(h, req).terminalResult, RESULTS.ACCEPTED)
    h.settleBle(2, { ok: true })
    t.is(h.coordinator.getPendingCount(), 0)
  }
})

test('BLE disconnect before decision sends UNAVAILABLE before close and waits for Pear evidence', async (t) => {
  for (const acked of [false, true]) {
    const h = harness()
    const req = receiveDestination(h)
    if (acked) h.settleBle(0, { ok: true })
    let resolved = false
    const pending = h.coordinator.disconnectBle().then(() => (resolved = true))
    await Promise.resolve()
    t.absent(resolved)
    const remote = decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT)[0]
    t.is(remote.payload.result, RESULTS.UNAVAILABLE)
    t.is(record(h, req).terminalLegs.local, 'BLE_DISCONNECTED')
    h.settlePear(1, { ok: true })
    await pending
    t.ok(resolved)
    t.is(h.coordinator.getPendingCount(), 0)
  }
})

test('already unusable route and close during DELIVERING_RESULTS never reroute or claim delivery', async (t) => {
  const h = harness({ pearCapacity: 1 })
  const req = deliverDestinationRequest(h)
  h.coordinator.onRouteClosed(h.channel)
  await h.coordinator.disconnectBle()
  t.is(h.coordinator.getPendingCount(), 0)
  t.is(decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT).length, 0)

  const q = harness()
  const r = deliverDestinationRequest(q)
  const bytes = decision(q.local, r.frame)
  const frame = decodeFrame(bytes)
  q.coordinator.receiveLocalDecision({ canonical: bytes, frame, key: keyOf(frame) })
  q.coordinator.onRouteClosed(q.channel)
  t.is(record(q, r).terminalLegs.remote, 'UNUSABLE_CHANNEL')
  q.settleBle(2, { ok: true })
  t.is(q.coordinator.getPendingCount(), 0)
})

// Exact-once cleanup, observers, append ownership, and stale callbacks.
test('source and destination stale callbacks are no-ops and reservations settle/cancel exactly once', async (t) => {
  const h = harness()
  const source = receiveSource(h)
  const sourceCallback = h.pear.commits[0].callback
  await h.coordinator.shutdown()
  noThrow(t, () => sourceCallback({ ok: true }), 'source late callback')
  t.is(h.coordinator.getPendingCount(), 0)
  t.is(h.duplicates.size, 1)

  const q = harness()
  const destination = receiveDestination(q)
  const destinationCallback = q.ble.commits[0].callback
  await q.coordinator.shutdown()
  noThrow(t, () => destinationCallback({ ok: true }), 'destination late callback')
  t.is(q.coordinator.getPendingCount(), 0)
  t.is(q.duplicates.size, 1)
  t.ok(source.response.committed && destination.response.committed)
})

test('observer exceptions never escape transport callbacks or prevent cleanup', (t) => {
  const h = harness({
    onStatus: () => {
      throw new Error('status observer')
    }
  })
  receiveSource(h)
  h.coordinator.onPearCapacity = () => {
    throw new Error('capacity observer')
  }
  noThrow(
    t,
    () => h.settlePear(0, { code: ERROR_CODES.INVALID_STATE }),
    'Pear observer exception isolated'
  )

  const q = harness({
    onStatus: () => {
      throw new Error('status observer')
    }
  })
  receiveSource(q)
  q.settlePear(0, { code: ERROR_CODES.INVALID_STATE })
  q.coordinator.onBleCapacity = () => {
    throw new Error('BLE observer')
  }
  noThrow(t, () => q.settleBle(1, { ok: true }), 'BLE observer exception isolated')
  t.is(q.coordinator.getPendingCount(), 0)
})

test('decision commit failures retain the key and settle every reserved terminal leg', (t) => {
  const h = harness()
  const req = deliverDestinationRequest(h)
  const bytes = decision(h.local, req.frame)
  const frame = decodeFrame(bytes)
  const key = keyOf(frame)
  h.coordinator.bleDelivery.commit = () => {
    throw new Error('BLE commit closed')
  }
  h.coordinator.commitPearSend = () => {
    throw new Error('Pear commit closed')
  }
  let response = null
  noThrow(
    t,
    () => {
      response = h.coordinator.receiveLocalDecision({ canonical: bytes, frame, key })
    },
    'decision commit failure is contained'
  )
  t.is(response.status, 'ACCEPTED')
  t.ok(h.duplicates.has(key))
  t.is(h.coordinator.getPendingCount(), 0)
})

test('result ACK commit failure retains key and still delivers the local result', (t) => {
  const h = harness()
  const req = deliverSourceRequest(h)
  const bytes = result(req.frame)
  const frame = decodeFrame(bytes)
  const key = keyOf(frame)
  h.coordinator.commitPearSend = () => {
    throw new Error('Pear ACK closed')
  }
  let response = null
  noThrow(
    t,
    () => {
      response = h.coordinator.receiveRemoteResult({
        canonical: bytes,
        frame,
        key,
        route: h.route,
        channel: h.channel
      })
    },
    'result ACK commit failure is contained'
  )
  t.is(response.status, 'ACCEPTED')
  t.ok(h.duplicates.has(key))
  t.is(decoded(h.ble, MESSAGE_TYPES.INTERACTION_RESULT).length, 1)
  h.settleBle(h.ble.commits.length - 1, { ok: true })
  t.is(h.coordinator.getPendingCount(), 0)
})

test('publisher appends only accepted local-destination frame once; reader and other results never append', async (t) => {
  const sourcePublisher = harness({ publisher: true })
  const sourceReq = deliverSourceRequest(sourcePublisher)
  const sourceBytes = result(sourceReq.frame, RESULTS.ACCEPTED)
  const sourceFrame = decodeFrame(sourceBytes)
  sourcePublisher.coordinator.receiveRemoteResult({
    canonical: sourceBytes,
    frame: sourceFrame,
    key: keyOf(sourceFrame),
    route: sourcePublisher.route,
    channel: sourcePublisher.channel
  })
  await Promise.resolve()
  await Promise.resolve()
  t.is(sourcePublisher.appended.length, 1)
  t.alike(sourcePublisher.appended[0], sourceBytes)

  const destinationPublisher = harness({ publisher: true })
  const destinationReq = deliverDestinationRequest(destinationPublisher)
  const decisionBytes = decision(destinationPublisher.local, destinationReq.frame)
  const decisionFrame = decodeFrame(decisionBytes)
  destinationPublisher.coordinator.receiveLocalDecision({
    canonical: decisionBytes,
    frame: decisionFrame,
    key: keyOf(decisionFrame)
  })
  await Promise.resolve()
  await Promise.resolve()
  t.is(destinationPublisher.appended.length, 1)
  t.ok(
    decodeFrame(destinationPublisher.appended[0]).destinationId.equals(destinationPublisher.local)
  )

  for (const publisher of [false, true]) {
    for (const value of [RESULTS.REJECTED, RESULTS.TIMEOUT, RESULTS.UNAVAILABLE, RESULTS.FAILED]) {
      const h = harness({ publisher })
      const req = deliverSourceRequest(h)
      const bytes = result(req.frame, value)
      const frame = decodeFrame(bytes)
      h.coordinator.receiveRemoteResult({
        canonical: bytes,
        frame,
        key: keyOf(frame),
        route: h.route,
        channel: h.channel
      })
      await Promise.resolve()
      t.is(h.appended.length, 0)
    }
  }
})

test('append rejection reports once and does not cancel either result delivery', async (t) => {
  const failure = new Error('append failed')
  const h = harness({
    publisher: true,
    appendAcceptedResult: () => Promise.reject(failure)
  })
  const req = deliverDestinationRequest(h)
  const bytes = decision(h.local, req.frame)
  const frame = decodeFrame(bytes)
  h.coordinator.receiveLocalDecision({ canonical: bytes, frame, key: keyOf(frame) })
  await Promise.resolve()
  await Promise.resolve()
  await Promise.resolve()
  await Promise.resolve()
  await Promise.resolve()
  await Promise.resolve()
  t.is(h.audits.length, 1)
  t.is(h.audits[0], failure)
  t.is(decoded(h.ble, MESSAGE_TYPES.INTERACTION_RESULT).length, 1)
  t.is(decoded(h.pear, MESSAGE_TYPES.INTERACTION_RESULT).length, 1)
})

test('shutdown cancels timers, releases all 32 record slots, is idempotent, and late timers commit no keys', async (t) => {
  const h = harness()
  const stale = []
  for (let i = 1; i <= 32; i++) {
    receiveSource(h, i)
    h.settlePear(i - 1, { ok: true })
    stale.push(h.clock.timers[h.clock.timers.length - 1].fn)
  }
  t.is(h.clock.pendingCount(), 32)
  const keyCount = h.duplicates.size
  await h.coordinator.shutdown()
  await h.coordinator.shutdown()
  t.is(h.coordinator.getPendingCount(), 0)
  t.is(h.clock.pendingCount(), 0)
  for (const callback of stale) callback()
  h.coordinator.onBleCapacity()
  h.coordinator.onPearCapacity(h.channel)
  t.is(h.duplicates.size, keyCount)
  t.is(decoded(h.ble, MESSAGE_TYPES.ERROR).length, 0)
})
