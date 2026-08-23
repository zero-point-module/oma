const { test } = require('brittle')
const { Router } = require('../lib/router')
const { RoutingTable } = require('../lib/routing-table')
const { decodeFrame, encodeFrame } = require('../lib/protocol-codec')
const {
  createAckFrame,
  createErrorFrame,
  createPeerListFrame,
  createWorldEventFrame
} = require('../lib/frame-factory')
const {
  ACK_STATUSES,
  ERROR_CODES,
  FLAGS,
  MESSAGE_TYPES,
  PRESENCE,
  RESULTS,
  WORLD_EVENTS
} = require('../lib/protocol-constants')

const GATEWAY = Buffer.alloc(16)
const id = (byte) => Buffer.alloc(16, byte)
const messageId = (value) => {
  const out = Buffer.alloc(8)
  out.writeBigUInt64BE(BigInt(value))
  return out
}

function frame(type, sourceId, destinationId, serial = 1n, extra = {}) {
  let flags = FLAGS.ACK_REQUIRED
  let payload = { interactionType: 1 }
  if (type === MESSAGE_TYPES.INTERACTION_DECISION) {
    flags |= FLAGS.RESPONSE
    payload = { requestSourceId: id(2), requestMessageId: messageId(99), decision: 1 }
  } else if (type === MESSAGE_TYPES.INTERACTION_RESULT) {
    flags |= FLAGS.RESPONSE
    payload = { requestSourceId: id(1), requestMessageId: messageId(99), result: RESULTS.ACCEPTED }
  } else if (type === MESSAGE_TYPES.WORLD_EVENT) {
    flags |= FLAGS.BROADCAST
    payload = { sequence: BigInt(extra.sequence ?? serial), eventType: WORLD_EVENTS.MOOD_BOOST }
  } else if (type === MESSAGE_TYPES.ACK) {
    flags = FLAGS.RESPONSE
    payload = {
      acknowledgedSourceId: id(2),
      acknowledgedMessageId: messageId(99),
      status: ACK_STATUSES.RECEIVED
    }
  } else if (type === MESSAGE_TYPES.ERROR) {
    flags = FLAGS.RESPONSE
    payload = {
      relatedSourceId: id(2),
      relatedMessageId: messageId(99),
      errorCode: ERROR_CODES.INVALID_STATE,
      detail: ''
    }
  }
  return encodeFrame({
    type,
    flags,
    messageId: messageId(serial),
    sourceId,
    destinationId,
    payload
  })
}

function fixture(options = {}) {
  const localOmaId = id(1)
  const remoteOmaId = id(2)
  const channel = { name: 'primary' }
  const routes = options.routes || new RoutingTable()
  if (!options.routes) {
    routes.setLocal(localOmaId.toString('hex'), { name: 'ble-link' })
    routes.addRemote({
      omaId: remoteOmaId.toString('hex'),
      peerPublicKey: Buffer.alloc(32, 3),
      channel,
      publisher: options.publisher !== false,
      openedAt: 1
    })
  }
  const log = []
  const bleCommits = []
  const pearCommits = []
  const bleCallbacks = []
  const pearCallbacks = []
  let bleAvailable = options.bleAvailable === undefined ? Infinity : options.bleAvailable
  let pearAvailable = options.pearAvailable === undefined ? Infinity : options.pearAvailable
  let nextId = 0n
  const consumedIds = []
  const bleDelivery = {
    localOmaId,
    reserve() {
      log.push('reserve:ble')
      if (bleAvailable <= 0) return null
      bleAvailable--
      return { kind: 'ble', n: log.length }
    },
    cancel(token) {
      log.push('cancel:ble')
      bleAvailable++
      if (options.bleCancelThrow) throw new Error('ble cancel')
    },
    commit(token, bytes, callback) {
      log.push('commit:ble')
      if (options.onBleCommit) options.onBleCommit(bytes)
      if (options.bleCommitThrow) throw new Error('ble commit')
      bleCommits.push(Buffer.from(bytes))
      bleCallbacks.push(callback)
    }
  }
  const deps = {
    routes,
    bleDelivery,
    messageIds: {
      next() {
        const value = messageId(++nextId)
        consumedIds.push(value.readBigUInt64BE())
        return value
      }
    },
    reservePearSend(sentChannel) {
      log.push(`reserve:pear:${sentChannel?.name || '?'}`)
      if (pearAvailable <= 0) return null
      pearAvailable--
      return { kind: 'pear', channel: sentChannel, n: log.length }
    },
    cancelPearSend() {
      log.push('cancel:pear')
      pearAvailable++
      if (options.pearCancelThrow) throw new Error('pear cancel')
    },
    commitPearSend(token, bytes, callback) {
      log.push(`commit:pear:${token.channel?.name || '?'}`)
      if (options.onPearCommit) options.onPearCommit(bytes)
      if (options.pearCommitThrow) throw new Error('pear commit')
      pearCommits.push({ channel: token.channel, bytes: Buffer.from(bytes) })
      pearCallbacks.push(callback)
    },
    createAckFrame: options.createAckFrame || createAckFrame,
    createErrorFrame: options.createErrorFrame || createErrorFrame,
    createPeerListFrame: options.createPeerListFrame || createPeerListFrame,
    onAction: options.onAction,
    onResult: options.onResult
  }
  const router = new Router(deps)
  return {
    router,
    deps,
    routes,
    channel,
    localOmaId,
    remoteOmaId,
    log,
    bleCommits,
    pearCommits,
    bleCallbacks,
    pearCallbacks,
    consumedIds,
    setBle(value) {
      bleAvailable = value
    },
    setPear(value) {
      pearAvailable = value
    }
  }
}

function lastDecoded(list) {
  const value = list[list.length - 1]
  return decodeFrame(value.bytes || value)
}
function keyFor(bytes) {
  const decoded = decodeFrame(bytes)
  return `${decoded.sourceId.toString('hex')}:${decoded.messageId.toString('hex')}`
}
function throws(t, fn, pattern) {
  let error = null
  try {
    fn()
  } catch (caught) {
    error = caught
  }
  t.ok(error)
  if (pattern) t.ok(pattern.test(error.message))
}

test('Router validates dependencies and malformed bytes never enter duplicate cache', (t) => {
  throws(t, () => new Router({}), /routes/)
  const f = fixture()
  throws(t, () => f.router.receiveLocal(Buffer.from('bad')), /frame|length|magic/i)
  t.is(f.router.duplicates.size, 0)
  t.alike(f.log, [])
})

test('cached duplicate runs before policy and never repeats the primary action', (t) => {
  const f = fixture()
  const bytes = frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId)
  const first = f.router.receiveLocal(bytes)
  const primary = f.pearCommits[0]
  f.routes.removeRemote(f.remoteOmaId.toString('hex'), f.channel)
  const duplicate = f.router.receiveLocal(bytes)
  t.is(first.status, 'ACCEPTED')
  t.is(duplicate.status, 'IGNORED_DUPLICATE')
  t.is(f.pearCommits.filter((item) => item.bytes.equals(bytes)).length, 1)
  t.ok(primary.bytes.equals(bytes))
  t.is(lastDecoded(f.bleCommits).payload.status, ACK_STATUSES.IGNORED_DUPLICATE)
})

test('duplicate lookup does not refresh insertion order and insertion 257 evicts key 1', (t) => {
  const f = fixture()
  const first = frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId, 1n)
  f.router.receiveLocal(first)
  for (let i = 2; i <= 256; i++) {
    f.router.receiveLocal(
      frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId, BigInt(i))
    )
  }
  f.router.receiveLocal(first)
  f.router.receiveLocal(frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId, 257n))
  t.is(f.router.duplicates.size, 256)
  t.absent(f.router.duplicates.has(keyFor(first)))
  t.ok(
    f.router.duplicates.has(
      keyFor(frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId, 2n))
    )
  )
})

test('local request uses exact route, preserves bytes, reserves both before insertion, and commits primary before ACK', (t) => {
  let f
  const options = {
    onPearCommit(bytes) {
      t.ok(f.router.duplicates.has(keyFor(bytes)))
    },
    onBleCommit(bytes) {
      if (decodeFrame(bytes).type === MESSAGE_TYPES.ACK) t.ok(f.pearCommits.length === 1)
    }
  }
  f = fixture(options)
  const bytes = frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId)
  const result = f.router.receiveLocal(bytes)
  t.is(result.action, 'SEND_REMOTE')
  t.is(f.pearCommits[0].channel, f.channel)
  t.ok(f.pearCommits[0].bytes.equals(bytes))
  t.alike(f.log.slice(0, 4), [
    'reserve:pear:primary',
    'reserve:ble',
    'commit:pear:primary',
    'commit:ble'
  ])
})

test('local unknown destination rejects without cache and sends DESTINATION_UNAVAILABLE', (t) => {
  const f = fixture()
  const bytes = frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, id(8))
  const result = f.router.receiveLocal(bytes)
  t.is(result.errorCode, ERROR_CODES.DESTINATION_UNAVAILABLE)
  t.absent(f.router.duplicates.has(keyFor(bytes)))
  t.is(lastDecoded(f.bleCommits).payload.errorCode, ERROR_CODES.DESTINATION_UNAVAILABLE)
})

test('local Pear-full and BLE-full roll back; exact retry executes as new', (t) => {
  const pearFull = fixture({ pearAvailable: 0 })
  const a = frame(MESSAGE_TYPES.INTERACTION_REQUEST, pearFull.localOmaId, pearFull.remoteOmaId)
  t.is(pearFull.router.receiveLocal(a).errorCode, ERROR_CODES.QUEUE_FULL)
  t.absent(pearFull.router.duplicates.has(keyFor(a)))
  t.is(lastDecoded(pearFull.bleCommits).payload.errorCode, ERROR_CODES.QUEUE_FULL)
  pearFull.setPear(1)
  t.is(pearFull.router.receiveLocal(a).status, 'ACCEPTED')

  const bleFull = fixture({ bleAvailable: 0 })
  const b = frame(MESSAGE_TYPES.INTERACTION_REQUEST, bleFull.localOmaId, bleFull.remoteOmaId)
  t.is(bleFull.router.receiveLocal(b).errorCode, ERROR_CODES.QUEUE_FULL)
  t.ok(bleFull.log.includes('cancel:pear'))
  t.absent(bleFull.router.duplicates.has(keyFor(b)))
  bleFull.setBle(1)
  t.is(bleFull.router.receiveLocal(b).status, 'ACCEPTED')
})

test('local primary commit failure removes key and cancels both untransferred reservations', (t) => {
  const f = fixture({ pearCommitThrow: true })
  const bytes = frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId)
  const result = f.router.receiveLocal(bytes)
  t.is(result.errorCode, ERROR_CODES.INTERNAL_ERROR)
  t.absent(f.router.duplicates.has(keyFor(bytes)))
  t.ok(f.log.includes('cancel:pear'))
  t.ok(f.log.includes('cancel:ble'))
})

test('primary ownership plus ACK failure retains key and suppresses retry primary', (t) => {
  const f = fixture({ bleCommitThrow: true })
  const bytes = frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.localOmaId, f.remoteOmaId)
  t.is(f.router.receiveLocal(bytes).status, 'ACCEPTED')
  t.ok(f.router.duplicates.has(keyFor(bytes)))
  const before = f.pearCommits.length
  f.router.receiveLocal(bytes)
  t.is(f.pearCommits.length, before)
})

test('local decision and unmatched local responses reject without cache or routing', (t) => {
  for (const type of [MESSAGE_TYPES.INTERACTION_DECISION, MESSAGE_TYPES.ACK, MESSAGE_TYPES.ERROR]) {
    const f = fixture()
    const destination = type === MESSAGE_TYPES.INTERACTION_DECISION ? GATEWAY : f.localOmaId
    const bytes = frame(type, f.localOmaId, destination)
    const result = f.router.receiveLocal(bytes)
    t.is(result.errorCode, ERROR_CODES.INVALID_STATE)
    t.absent(f.router.duplicates.has(keyFor(bytes)))
    t.is(f.pearCommits.length, 0)
  }
})

test('remote result rejects without cache, BLE delivery, or append side effects', (t) => {
  const f = fixture()
  const bytes = frame(MESSAGE_TYPES.INTERACTION_RESULT, f.remoteOmaId, f.localOmaId)
  const result = f.router.receiveRemote(bytes, f.channel)
  t.is(result.errorCode, ERROR_CODES.INVALID_STATE)
  t.absent(f.router.duplicates.has(keyFor(bytes)))
  t.is(f.bleCommits.length, 0)
  t.is(lastDecoded(f.pearCommits).payload.errorCode, ERROR_CODES.INVALID_STATE)
})

test('remote request enforces source, destination, and exact channel ownership', (t) => {
  const cases = [
    (f) => [
      frame(MESSAGE_TYPES.INTERACTION_REQUEST, id(7), f.localOmaId),
      f.channel,
      ERROR_CODES.INVALID_SOURCE
    ],
    (f) => [
      frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.remoteOmaId, id(7)),
      f.channel,
      ERROR_CODES.INVALID_DESTINATION
    ],
    (f) => [
      frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.remoteOmaId, f.localOmaId),
      { name: 'impostor' },
      ERROR_CODES.INVALID_STATE
    ]
  ]
  for (const make of cases) {
    const f = fixture()
    const [bytes, channel, code] = make(f)
    t.is(f.router.receiveRemote(bytes, channel).errorCode, code)
    t.absent(f.router.duplicates.has(keyFor(bytes)))
    t.is(f.bleCommits.length, 0)
  }
})

test('remote reserves BLE then same-channel Pear, inserts, commits BLE before ACK', (t) => {
  let f
  f = fixture({
    onBleCommit(bytes) {
      t.ok(f.router.duplicates.has(keyFor(bytes)))
    }
  })
  const bytes = frame(MESSAGE_TYPES.INTERACTION_REQUEST, f.remoteOmaId, f.localOmaId)
  t.is(f.router.receiveRemote(bytes, f.channel).status, 'ACCEPTED')
  t.ok(f.bleCommits[0].equals(bytes))
  t.is(f.pearCommits[0].channel, f.channel)
  t.is(lastDecoded(f.pearCommits).payload.status, ACK_STATUSES.RECEIVED)
  t.alike(f.log.slice(0, 4), [
    'reserve:ble',
    'reserve:pear:primary',
    'commit:ble',
    'commit:pear:primary'
  ])
})

test('remote BLE-full and Pear-full roll back and exact retry succeeds', (t) => {
  const bleFull = fixture({ bleAvailable: 0, pearAvailable: 1 })
  const a = frame(MESSAGE_TYPES.INTERACTION_REQUEST, bleFull.remoteOmaId, bleFull.localOmaId)
  t.is(bleFull.router.receiveRemote(a, bleFull.channel).errorCode, ERROR_CODES.QUEUE_FULL)
  t.absent(bleFull.router.duplicates.has(keyFor(a)))
  t.is(bleFull.bleCommits.length, 0)
  bleFull.setBle(1)
  bleFull.setPear(1)
  t.is(bleFull.router.receiveRemote(a, bleFull.channel).status, 'ACCEPTED')

  const pearFull = fixture({ pearAvailable: 0 })
  const b = frame(MESSAGE_TYPES.INTERACTION_REQUEST, pearFull.remoteOmaId, pearFull.localOmaId)
  t.is(pearFull.router.receiveRemote(b, pearFull.channel).errorCode, ERROR_CODES.QUEUE_FULL)
  t.ok(pearFull.log.includes('cancel:ble'))
  t.absent(pearFull.router.duplicates.has(keyFor(b)))
  t.is(pearFull.bleCommits.length, 0)
  pearFull.setPear(1)
  t.is(pearFull.router.receiveRemote(b, pearFull.channel).status, 'ACCEPTED')
})

test('WORLD_EVENT accepts BigInt publisher sequence and reports gaps', (t) => {
  const f = fixture()
  const one = createWorldEventFrame({ sequence: 1n, eventType: WORLD_EVENTS.MOOD_BOOST })
  t.is(f.router.receiveRemote(one, f.channel).status, 'ACCEPTED')
  t.is(f.router.worldState.lastWorldSequence, 1n)
  t.ok(f.bleCommits[0].equals(one))
  const gap = createWorldEventFrame({ sequence: 3n, eventType: WORLD_EVENTS.MOOD_BOOST })
  t.is(f.router.receiveRemote(gap, f.channel).errorCode, ERROR_CODES.SEQUENCE_GAP)
  t.absent(f.router.duplicates.has(keyFor(gap)))
  t.is(f.router.worldState.lastWorldSequence, 1n)
})

test('replicated WORLD_EVENT shares live sequence state and never delivers twice', (t) => {
  const f = fixture({ publisher: false })
  const event = createWorldEventFrame({ sequence: 1n, eventType: WORLD_EVENTS.MOOD_BOOST })
  t.is(f.router.receiveReplicatedWorldEvent(event).status, 'ACCEPTED')
  t.ok(f.bleCommits[0].equals(event))
  t.is(f.router.worldState.lastWorldSequence, 1n)
  t.is(f.router.receiveRemote(event, f.channel).status, 'IGNORED_DUPLICATE')
  t.is(f.bleCommits.filter((bytes) => bytes.equals(event)).length, 1)
})

test('reader WORLD_EVENT rejects after sequence check without cache or BLE and duplicate precedes ownership', (t) => {
  const reader = fixture({ publisher: false })
  const event = createWorldEventFrame({ sequence: 1n, eventType: WORLD_EVENTS.MOOD_BOOST })
  const result = reader.router.receiveRemote(event, reader.channel)
  t.is(result.errorCode, ERROR_CODES.INVALID_STATE)
  t.absent(reader.router.duplicates.has(keyFor(event)))
  t.is(reader.bleCommits.length, 0)
  t.is(lastDecoded(reader.pearCommits).payload.errorCode, ERROR_CODES.INVALID_STATE)
  reader.router.duplicates.set(keyFor(event), true)
  t.is(reader.router.receiveRemote(event, reader.channel).status, 'IGNORED_DUPLICATE')
  t.is(lastDecoded(reader.pearCommits).payload.status, ACK_STATUSES.IGNORED_DUPLICATE)
})

test('WORLD_EVENT rollback restores sequence before ownership but retains sequence after ownership', (t) => {
  const before = fixture({ bleCommitThrow: true })
  const event = createWorldEventFrame({ sequence: 1n, eventType: WORLD_EVENTS.MOOD_BOOST })
  t.is(before.router.receiveRemote(event, before.channel).errorCode, ERROR_CODES.INTERNAL_ERROR)
  t.is(before.router.worldState.lastWorldSequence, 0n)
  t.absent(before.router.duplicates.has(keyFor(event)))

  const after = fixture({ pearCommitThrow: true })
  t.is(after.router.receiveRemote(event, after.channel).status, 'ACCEPTED')
  t.is(after.router.worldState.lastWorldSequence, 1n)
  t.ok(after.router.duplicates.has(keyFor(event)))
  t.is(after.router.receiveRemote(event, after.channel).status, 'REJECTED')
})

test('route add/remove uses exact owner and stale close cannot remove replacement', (t) => {
  const f = fixture()
  const old = f.routes.removeRemote(f.remoteOmaId.toString('hex'), f.channel)
  const replacement = { name: 'replacement' }
  f.router.addRemoteRoute({ ...old, channel: replacement, openedAt: 2 })
  t.is(f.router.removeRemoteRoute(f.remoteOmaId.toString('hex'), f.channel), null)
  t.is(f.routes.resolve(f.remoteOmaId.toString('hex')).route.channel, replacement)
  t.is(f.router.removeRemoteRoute(f.remoteOmaId.toString('hex'), replacement).channel, replacement)
})

test('PEER_LIST uses BLE, process IDs, ONLINE peers, max eight, and material add/remove', (t) => {
  const routes = new RoutingTable()
  const f = fixture({ routes })
  routes.setLocal(f.localOmaId.toString('hex'), {})
  for (let i = 2; i <= 9; i++) {
    f.router.addRemoteRoute({
      omaId: id(i).toString('hex'),
      peerPublicKey: Buffer.alloc(32, i),
      channel: { name: `c${i}` },
      publisher: i === 2,
      openedAt: i
    })
    const callback = f.bleCallbacks.shift()
    if (callback) callback({ ok: true })
  }
  const list = lastDecoded(f.bleCommits)
  t.is(list.type, MESSAGE_TYPES.PEER_LIST)
  t.is(list.payload.peers.length, 8)
  t.ok(list.payload.peers.every((peer) => peer.presence === PRESENCE.ONLINE))
  t.is(list.messageId.readBigUInt64BE(), f.consumedIds[f.consumedIds.length - 1])
  t.is(f.bleCommits.length, 8)
  const route = routes.listPeers()[0]
  f.bleCallbacks.shift()?.({ ok: true })
  f.router.removeRemoteRoute(route.omaId, route.channel)
  t.is(lastDecoded(f.bleCommits).payload.peers.length, 7)
})

test('BLE-full PEER_LIST changes coalesce latest snapshot without obsolete message IDs', (t) => {
  const routes = new RoutingTable()
  const f = fixture({ routes, bleAvailable: 0 })
  routes.setLocal(f.localOmaId.toString('hex'), {})
  const a = {
    omaId: id(2).toString('hex'),
    peerPublicKey: Buffer.alloc(32, 2),
    channel: { name: 'a' },
    publisher: true,
    openedAt: 1
  }
  const b = {
    omaId: id(3).toString('hex'),
    peerPublicKey: Buffer.alloc(32, 3),
    channel: { name: 'b' },
    publisher: false,
    openedAt: 2
  }
  f.router.addRemoteRoute(a)
  f.router.addRemoteRoute(b)
  f.router.removeRemoteRoute(a.omaId, a.channel)
  t.is(f.consumedIds.length, 0)
  t.is(f.bleCommits.length, 0)
  f.setBle(1)
  const c = {
    omaId: id(4).toString('hex'),
    peerPublicKey: Buffer.alloc(32, 4),
    channel: { name: 'c' },
    publisher: true,
    openedAt: 3
  }
  f.router.addRemoteRoute(c)
  t.is(f.consumedIds.length, 1)
  const peers = lastDecoded(f.bleCommits).payload.peers.map((peer) => peer.omaId.toString('hex'))
  t.alike(peers, [b.omaId, c.omaId])
})

test('observer errors are contained and close rejects new work and peer-list pumping', (t) => {
  const action = fixture({
    onAction() {
      throw new Error('observer action')
    }
  })
  const local = frame(MESSAGE_TYPES.INTERACTION_REQUEST, action.localOmaId, action.remoteOmaId)
  let actionError = null
  try {
    action.router.receiveLocal(local)
  } catch (error) {
    actionError = error
  }
  t.is(actionError, null)

  const results = fixture({
    onResult() {
      throw new Error('observer result')
    }
  })
  const remote = frame(MESSAGE_TYPES.INTERACTION_REQUEST, results.remoteOmaId, results.localOmaId)
  results.router.receiveRemote(remote, results.channel)
  let resultError = null
  try {
    results.bleCallbacks[0]({ ok: true })
  } catch (error) {
    resultError = error
  }
  t.is(resultError, null)

  const closed = fixture()
  closed.router.close()
  t.is(
    closed.router.receiveLocal(
      frame(MESSAGE_TYPES.INTERACTION_REQUEST, closed.localOmaId, closed.remoteOmaId)
    ).errorCode,
    ERROR_CODES.INVALID_STATE
  )
  const count = closed.bleCommits.length
  const route = closed.routes.removeRemote(closed.remoteOmaId.toString('hex'), closed.channel)
  closed.router.addRemoteRoute({ ...route, channel: { name: 'new' }, openedAt: 2 })
  t.is(closed.bleCommits.length, count)
})
