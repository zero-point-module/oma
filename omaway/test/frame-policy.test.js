const { test } = require('brittle')

const { ERROR_CODES, MESSAGE_TYPES } = require('../lib/protocol-constants')
const {
  FramePolicyError,
  authorizeBleOutput,
  authorizeLocalFrame,
  authorizeRemoteFrame
} = require('../lib/frame-policy')

const gateway = Buffer.alloc(16)
const localId = Buffer.alloc(16, 0x11)
const remoteId = Buffer.alloc(16, 0x22)
const otherId = Buffer.alloc(16, 0x33)

function frame(type, sourceId, destinationId) {
  return { type, sourceId, destinationId, messageId: Buffer.alloc(8, 1), payload: {} }
}

function rejects(t, operation, reason, wireCode) {
  try {
    operation()
    t.fail(`${reason} was accepted`)
  } catch (error) {
    t.ok(error instanceof FramePolicyError)
    t.is(error.reason, reason)
    t.is(error.wireCode, wireCode)
  }
}

test('local request requires the connected source and a known remote route', (t) => {
  const route = { channel: {} }
  const routes = {
    resolve: (id) => (id === remoteId.toString('hex') ? { kind: 'remote', route } : null)
  }
  t.alike(
    authorizeLocalFrame(frame(MESSAGE_TYPES.INTERACTION_REQUEST, localId, remoteId), {
      localOmaId: localId,
      routes
    }),
    { type: 'SEND_REMOTE', route }
  )
  rejects(
    t,
    () =>
      authorizeLocalFrame(frame(MESSAGE_TYPES.INTERACTION_REQUEST, otherId, remoteId), {
        localOmaId: localId,
        routes
      }),
    'INVALID_SOURCE',
    ERROR_CODES.INVALID_SOURCE
  )
  rejects(
    t,
    () =>
      authorizeLocalFrame(frame(MESSAGE_TYPES.INTERACTION_REQUEST, localId, otherId), {
        localOmaId: localId,
        routes
      }),
    'DESTINATION_UNAVAILABLE',
    ERROR_CODES.DESTINATION_UNAVAILABLE
  )
})

test('local decision targets the gateway and enters decision handling', (t) => {
  t.alike(
    authorizeLocalFrame(frame(MESSAGE_TYPES.INTERACTION_DECISION, localId, gateway), {
      localOmaId: localId
    }),
    { type: 'HANDLE_LOCAL_DECISION' }
  )
  rejects(
    t,
    () =>
      authorizeLocalFrame(frame(MESSAGE_TYPES.INTERACTION_DECISION, localId, remoteId), {
        localOmaId: localId
      }),
    'INVALID_DESTINATION',
    ERROR_CODES.INVALID_DESTINATION
  )
})

test('local ACK and ERROR must match an active local delivery', (t) => {
  const delivery = {}
  for (const type of [MESSAGE_TYPES.ACK, MESSAGE_TYPES.ERROR]) {
    t.alike(
      authorizeLocalFrame(frame(type, localId, gateway), {
        localOmaId: localId,
        matchLocalDelivery: () => delivery
      }),
      { type: 'RESOLVE_LOCAL_DELIVERY', delivery }
    )
    rejects(
      t,
      () => authorizeLocalFrame(frame(type, localId, gateway), { localOmaId: localId }),
      'INVALID_STATE',
      ERROR_CODES.INVALID_STATE
    )
  }
})

test('local policy rejects unsupported directions', (t) => {
  rejects(
    t,
    () =>
      authorizeLocalFrame(frame(MESSAGE_TYPES.HELLO, localId, gateway), { localOmaId: localId }),
    'INVALID_STATE',
    ERROR_CODES.INVALID_STATE
  )
})

test('remote request and result require handshake source and local unicast destination', (t) => {
  const channel = {}
  for (const type of [MESSAGE_TYPES.INTERACTION_REQUEST, MESSAGE_TYPES.INTERACTION_RESULT]) {
    t.alike(
      authorizeRemoteFrame(frame(type, remoteId, localId), {
        localOmaId: localId,
        remoteOmaId: remoteId,
        channel
      }),
      { type: 'SEND_LOCAL_BLE' }
    )
    rejects(
      t,
      () =>
        authorizeRemoteFrame(frame(type, otherId, localId), {
          localOmaId: localId,
          remoteOmaId: remoteId,
          channel
        }),
      'INVALID_SOURCE',
      ERROR_CODES.INVALID_SOURCE
    )
    rejects(
      t,
      () =>
        authorizeRemoteFrame(frame(type, remoteId, otherId), {
          localOmaId: localId,
          remoteOmaId: remoteId,
          channel
        }),
      'INVALID_DESTINATION',
      ERROR_CODES.INVALID_DESTINATION
    )
  }
})

test('remote world event requires gateway ids and exact active publisher channel', (t) => {
  const channel = {}
  const route = { omaId: remoteId.toString('hex'), channel, publisher: true }
  const world = frame(MESSAGE_TYPES.WORLD_EVENT, gateway, gateway)
  t.alike(
    authorizeRemoteFrame(world, {
      localOmaId: localId,
      remoteOmaId: remoteId,
      channel,
      remoteRoute: route
    }),
    { type: 'SEND_LOCAL_BLE' }
  )
  for (const context of [
    { channel, remoteRoute: { channel, publisher: false } },
    { channel: {}, remoteRoute: route },
    { channel, remoteRoute: { channel: {}, publisher: true } },
    {
      channel,
      remoteRoute: { omaId: otherId.toString('hex'), channel, publisher: true }
    }
  ]) {
    rejects(
      t,
      () => authorizeRemoteFrame(world, { localOmaId: localId, remoteOmaId: remoteId, ...context }),
      'INVALID_STATE',
      ERROR_CODES.INVALID_STATE
    )
  }
  rejects(
    t,
    () =>
      authorizeRemoteFrame(frame(MESSAGE_TYPES.WORLD_EVENT, remoteId, gateway), {
        localOmaId: localId,
        remoteOmaId: remoteId,
        channel,
        remoteRoute: route
      }),
    'INVALID_SOURCE',
    ERROR_CODES.INVALID_SOURCE
  )
  rejects(
    t,
    () =>
      authorizeRemoteFrame(frame(MESSAGE_TYPES.WORLD_EVENT, gateway, localId), {
        localOmaId: localId,
        remoteOmaId: remoteId,
        channel,
        remoteRoute: route
      }),
    'INVALID_DESTINATION',
    ERROR_CODES.INVALID_DESTINATION
  )
})

test('remote ACK and ERROR match an active send on the same channel', (t) => {
  const channel = {}
  const send = {}
  for (const type of [MESSAGE_TYPES.ACK, MESSAGE_TYPES.ERROR]) {
    t.alike(
      authorizeRemoteFrame(frame(type, gateway, gateway), {
        localOmaId: localId,
        remoteOmaId: remoteId,
        channel,
        matchRemoteSend: (candidate, owner) => (owner === channel ? send : null)
      }),
      { type: 'RESOLVE_REMOTE_SEND', send }
    )
    rejects(
      t,
      () =>
        authorizeRemoteFrame(frame(type, gateway, gateway), {
          localOmaId: localId,
          remoteOmaId: remoteId,
          channel,
          matchRemoteSend: () => null
        }),
      'INVALID_STATE',
      ERROR_CODES.INVALID_STATE
    )
  }
})

test('remote policy rejects unsupported directions', (t) => {
  rejects(
    t,
    () =>
      authorizeRemoteFrame(frame(MESSAGE_TYPES.INTERACTION_DECISION, remoteId, gateway), {
        localOmaId: localId,
        remoteOmaId: remoteId,
        channel: {}
      }),
    'INVALID_STATE',
    ERROR_CODES.INVALID_STATE
  )
})

test('BLE output permits only section 14.3 frame types and origins', (t) => {
  const allowed = [
    frame(MESSAGE_TYPES.HELLO, gateway, localId),
    frame(MESSAGE_TYPES.PEER_LIST, gateway, localId),
    frame(MESSAGE_TYPES.INTERACTION_REQUEST, remoteId, localId),
    frame(MESSAGE_TYPES.INTERACTION_RESULT, remoteId, localId),
    frame(MESSAGE_TYPES.WORLD_EVENT, gateway, gateway),
    frame(MESSAGE_TYPES.ACK, gateway, localId),
    frame(MESSAGE_TYPES.ERROR, gateway, localId)
  ]
  for (const candidate of allowed) {
    t.alike(authorizeBleOutput(candidate, { localOmaId: localId }), { type: 'SEND_LOCAL_BLE' })
  }
  for (const candidate of [
    frame(MESSAGE_TYPES.PRESENCE_UPDATE, gateway, localId),
    frame(MESSAGE_TYPES.INTERACTION_DECISION, localId, gateway),
    frame(MESSAGE_TYPES.HELLO, remoteId, localId),
    frame(MESSAGE_TYPES.INTERACTION_REQUEST, remoteId, otherId),
    frame(MESSAGE_TYPES.WORLD_EVENT, remoteId, gateway),
    frame(MESSAGE_TYPES.ACK, remoteId, localId)
  ]) {
    rejects(
      t,
      () => authorizeBleOutput(candidate, { localOmaId: localId }),
      'INVALID_STATE',
      ERROR_CODES.INVALID_STATE
    )
  }
})
