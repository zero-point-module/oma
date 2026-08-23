const { test } = require('brittle')

const { ERROR_CODES } = require('../lib/protocol-constants')
const { RouteError, RoutingTable, requireOppositePeerRoles } = require('../lib/routing-table')

const localId = '01010101010101010101010101010101'
const remoteId = '02020202020202020202020202020202'

function route(omaId = remoteId, channel = {}) {
  return {
    omaId,
    peerPublicKey: Buffer.alloc(32, 0x55),
    channel,
    publisher: true,
    openedAt: 123
  }
}

function rejects(t, operation, reason, wireCode = null) {
  try {
    operation()
    t.fail(`${reason} was accepted`)
  } catch (error) {
    t.ok(error instanceof RouteError)
    t.is(error.reason, reason)
    t.is(error.wireCode, wireCode)
  }
}

test('routing table owns one optional local route', (t) => {
  const table = new RoutingTable()
  const owner = {}
  t.is(table.local, null)
  t.alike(table.setLocal(localId, owner), { omaId: localId, channel: owner })
  t.is(table.resolve(localId).kind, 'local')
  rejects(t, () => table.setLocal(remoteId, {}), 'LOCAL_ROUTE_ACTIVE')
  t.is(table.removeLocal({}), null)
  t.is(table.removeLocal(owner).omaId, localId)
})

test('route keys require exact nonzero lowercase Oma ids', (t) => {
  const table = new RoutingTable()
  for (const omaId of ['', '02'.repeat(15), '02'.repeat(17), 'A2'.repeat(16), '0'.repeat(32)]) {
    rejects(t, () => table.addRemote(route(omaId)), 'INVALID_OMA_ID')
  }
})

test('remote route stores complete ownership metadata', (t) => {
  const table = new RoutingTable()
  const candidate = route()
  const stored = table.addRemote(candidate)
  t.not(stored, candidate)
  t.alike(stored, candidate)
  candidate.omaId = localId
  candidate.publisher = false
  t.is(table.resolve(remoteId).route.omaId, remoteId)
  t.is(table.resolve(remoteId).route.publisher, true)
})

test('remote routes reject duplicate active ownership until exact owner closes', (t) => {
  const table = new RoutingTable()
  const oldChannel = {}
  const nextChannel = {}
  table.addRemote(route(remoteId, oldChannel))
  rejects(t, () => table.addRemote(route(remoteId, nextChannel)), 'ROUTE_OWNERSHIP_CONFLICT')
  t.is(table.removeRemote(remoteId, nextChannel), null)
  t.is(table.resolve(remoteId).route.channel, oldChannel)
  t.is(table.removeRemote(remoteId, oldChannel).channel, oldChannel)
  t.is(table.addRemote(route(remoteId, nextChannel)).channel, nextChannel)
})

test('one channel cannot own two remote Oma routes', (t) => {
  const table = new RoutingTable()
  const channel = {}
  table.addRemote(route(remoteId, channel))
  rejects(
    t,
    () => table.addRemote(route('03030303030303030303030303030303', channel)),
    'CHANNEL_ROUTE_ACTIVE'
  )
})

test('routing table limits active remote routes and peer exposure to eight', (t) => {
  const table = new RoutingTable()
  for (let value = 1; value <= 8; value++) {
    table.addRemote(route(value.toString(16).padStart(32, '0'), {}))
  }
  t.is(table.listPeers().length, 8)
  rejects(
    t,
    () => table.addRemote(route('00000000000000000000000000000009', {})),
    'ROUTE_TABLE_FULL'
  )
})

test('unknown destination returns destination unavailable', (t) => {
  const table = new RoutingTable()
  rejects(
    t,
    () => table.resolve(remoteId),
    'DESTINATION_UNAVAILABLE',
    ERROR_CODES.DESTINATION_UNAVAILABLE
  )
})

test('same-role peer policy requires one publisher and one reader', (t) => {
  t.alike(requireOppositePeerRoles(true, false), {
    localPublisher: true,
    remotePublisher: false
  })
  t.alike(requireOppositePeerRoles(false, true), {
    localPublisher: false,
    remotePublisher: true
  })
  rejects(t, () => requireOppositePeerRoles(true, true), 'ROLE_CONFLICT')
  rejects(t, () => requireOppositePeerRoles(false, false), 'ROLE_CONFLICT')
  rejects(t, () => requireOppositePeerRoles(1, false), 'INVALID_ROLE')
})
