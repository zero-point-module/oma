const { test } = require('brittle')
const fs = require('bare-fs')
const path = require('bare-path')
const Corestore = require('corestore')
const createTestnet = require('hyperdht/testnet')
const Protomux = require('protomux')
const { openWorldStore } = require('../lib/world-store')
const { decodeFrame } = require('../lib/protocol-codec')
const { WorldNetwork } = require('../lib/world-network')
const { createPearChannel, validateRolePair } = require('../lib/pear-channel')

const pkg = require('../package.json')
const FRAME = 0
const TIMEOUT = 10000

function gate(label, timeout = TIMEOUT) {
  let resolve
  let reject
  const promise = new Promise((res, rej) => {
    resolve = res
    reject = rej
  })
  const timer = setTimeout(() => reject(new Error(`Timed out: ${label}`)), timeout)
  return {
    promise: promise.finally(() => clearTimeout(timer)),
    resolve,
    reject
  }
}

function bounded(label, promise, timeout = TIMEOUT) {
  const timer = gate(label, timeout)
  promise.then(timer.resolve, timer.reject)
  return timer.promise
}

function handshake(worldKey, omaId, publisher) {
  return {
    protocol_version: 1,
    world_key: worldKey,
    connected_oma_id: omaId,
    omaway_version: pkg.version,
    publisher
  }
}

async function closeAll(resources) {
  await bounded(
    'resource teardown',
    Promise.allSettled(
      resources.filter(Boolean).map((resource) => resource.destroy?.() || resource.close?.())
    ),
    TIMEOUT
  )
}

test('world networking is gated by one validated local Oma ID', async (t) => {
  const storage = await t.tmp()
  const world = await openWorldStore({ storage, role: 'publisher' })
  let constructions = 0
  let joins = 0
  let swarmOptions = null
  const network = new WorldNetwork({
    world,
    role: 'publisher',
    omawayVersion: pkg.version,
    createSwarm(options) {
      swarmOptions = options
      constructions++
      return {
        on() {},
        join() {
          joins++
          return { flushed: () => Promise.resolve(), destroy: () => Promise.resolve() }
        },
        destroy: () => Promise.resolve()
      }
    }
  })

  try {
    t.is(constructions, 0)
    await t.exception(network.start(Buffer.alloc(16)), /invalid/i)
    await t.exception(network.start(Buffer.alloc(15, 1)), /invalid/i)
    t.is(constructions, 0)
    t.is(joins, 0)
    await network.start(Buffer.alloc(16, 1))
    t.is(constructions, 1)
    t.is(joins, 1)
    t.alike(swarmOptions, {})
    await network.start(Buffer.alloc(16, 1))
    t.is(constructions, 1)
    t.is(joins, 1)
  } finally {
    await network.destroy()
    await world.close()
  }
})

test('oma/1 rejects equal peer roles', (t) => {
  t.exception(() => validateRolePair({ publisher: true }, { publisher: true }), /conflict/i)
  t.exception(() => validateRolePair({ publisher: false }, { publisher: false }), /conflict/i)
})

test('invalid oma/1 input closes its channel without escaping event callbacks', (t) => {
  const worldKey = Buffer.alloc(32, 1)
  const local = handshake(worldKey, Buffer.alloc(16, 1), true)
  const errors = []

  function fixture() {
    let spec = null
    const channel = {
      closes: 0,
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
    createPearChannel({
      mux,
      localHandshake: local,
      worldKey,
      onError: (error) => errors.push(error)
    })
    return { channel, spec }
  }

  const badRole = fixture()
  let escaped = null
  try {
    badRole.spec.onopen(handshake(worldKey, Buffer.alloc(16, 2), true), badRole.channel)
  } catch (error) {
    escaped = error
  }
  t.is(escaped, null)
  t.is(badRole.channel.closes, 1)

  const badFrame = fixture()
  try {
    badFrame.spec.messages[FRAME].onmessage(Buffer.alloc(1), badFrame.channel)
  } catch (error) {
    escaped = error
  }
  t.is(escaped, null)
  t.is(badFrame.channel.closes, 1)
  t.is(errors.length, 2)
})

test('world Corestore and oma/1 coexist on one loopback connection while updater stays isolated', async (t) => {
  const testnet = await bounded('testnet ready', createTestnet(3, { host: '127.0.0.1' }), 5000)
  const bootstrap = testnet.bootstrap.map(({ host, port }) => ({ host, port }))
  t.ok(bootstrap.length > 0)
  for (const address of bootstrap) {
    t.is(address.host, '127.0.0.1')
    t.ok(Number.isInteger(address.port) && address.port >= 1 && address.port <= 65535)
  }

  const publisher = await openWorldStore({ storage: await t.tmp(), role: 'publisher' })
  const reader = await openWorldStore({
    storage: await t.tmp(),
    role: 'reader',
    worldKey: publisher.key
  })
  t.alike(reader.discoveryKey, publisher.discoveryKey)

  const ready = gate('both oma/1 channels', TIMEOUT)
  let frameReceived = null
  const state = { publisher: null, reader: null, opens: 0, connections: [] }
  const makeNetwork = (world, role, omaId) =>
    new WorldNetwork({
      world,
      role,
      bootstrap,
      omawayVersion: pkg.version,
      onConnection(connection) {
        state.connections.push({ role, connection })
      },
      onFrame(frame, channel, connection) {
        frameReceived?.resolve({ frame, channel, connection })
      },
      onReady(channel, remote, connection, mux) {
        state[role] = { channel, remote, connection, mux }
        if (++state.opens === 2) ready.resolve()
      }
    })

  const publisherNetwork = makeNetwork(publisher, 'publisher', Buffer.alloc(16, 1))
  const readerNetwork = makeNetwork(reader, 'reader', Buffer.alloc(16, 2))

  const updaterPublisherStore = new Corestore(await t.tmp())
  const updaterReaderStore = new Corestore(await t.tmp())
  const updaterPublisherCore = updaterPublisherStore.get({ name: 'updater' })
  await Promise.all([
    updaterPublisherStore.ready(),
    updaterReaderStore.ready(),
    updaterPublisherCore.ready()
  ])
  const updaterReaderCore = updaterReaderStore.get({ key: updaterPublisherCore.key })
  await updaterReaderCore.ready()
  const Hyperswarm = require('hyperswarm')
  const updaterPublisherSwarm = new Hyperswarm({ bootstrap })
  const updaterReaderSwarm = new Hyperswarm({ bootstrap })
  const updaterConnected = gate('updater connection')
  const updaterConnections = []
  for (const [swarm, store] of [
    [updaterPublisherSwarm, updaterPublisherStore],
    [updaterReaderSwarm, updaterReaderStore]
  ]) {
    swarm.on('connection', (connection) => {
      connection.on('error', () => {})
      store.replicate(connection)
      updaterConnections.push(connection)
      const mux = Protomux.from(connection)
      t.absent(mux.opened({ protocol: 'oma/1' }))
      t.is(mux.getLastChannel({ protocol: 'oma/1' }), null)
      if (updaterConnections.length === 2) updaterConnected.resolve()
    })
  }

  const updaterTopic = Buffer.alloc(32, 9)
  const updaterPublisherDiscovery = updaterPublisherSwarm.join(updaterTopic, {
    server: true,
    client: false
  })
  let updaterReaderDiscovery = null

  try {
    await Promise.all([
      publisherNetwork.start(Buffer.alloc(16, 1)),
      updaterPublisherDiscovery.flushed()
    ])
    updaterReaderDiscovery = updaterReaderSwarm.join(updaterTopic, {
      server: false,
      client: true
    })
    await Promise.all([
      readerNetwork.start(Buffer.alloc(16, 2)),
      updaterReaderDiscovery.flushed(),
      updaterConnected.promise,
      ready.promise
    ])

    t.is(state.connections.filter(({ role }) => role === 'publisher').length, 1)
    t.is(state.connections.filter(({ role }) => role === 'reader').length, 1)
    t.is(state.publisher.remote.publisher, false)
    t.is(state.reader.remote.publisher, true)
    t.is(
      state.publisher.connection,
      state.connections.find((item) => item.role === 'publisher').connection
    )
    t.is(
      state.reader.connection,
      state.connections.find((item) => item.role === 'reader').connection
    )
    t.is(Protomux.from(state.publisher.connection), state.publisher.mux)
    t.is(Protomux.from(state.reader.connection), state.reader.mux)
    t.ok(state.publisher.mux.opened({ protocol: 'oma/1' }))
    t.ok(state.reader.mux.opened({ protocol: 'oma/1' }))

    const duplicate = createPearChannel({
      mux: state.reader.mux,
      localHandshake: handshake(publisher.key, Buffer.alloc(16, 2), false),
      worldKey: publisher.key,
      onFrame() {}
    })
    t.is(duplicate, null)
    t.is(state.reader.channel, state.reader.mux.getLastChannel({ protocol: 'oma/1' }))

    const fixture = fs.readFileSync(
      path.join(__dirname, '../../protocol/vectors/valid/interaction-request.bin')
    )
    decodeFrame(fixture)
    const worldBlock = Buffer.from('task-9-world-block')
    frameReceived = gate('canonical FRAME', 5000)
    const blockReceived = reader.core.get(0)
    await publisher.core.append(worldBlock)
    state.reader.channel.messages[FRAME].send(fixture)
    const [{ frame, channel, connection }, block] = await Promise.all([
      frameReceived.promise,
      bounded('world block replication', blockReceived)
    ])
    t.alike(frame, fixture)
    t.alike(block, worldBlock)
    t.is(channel, state.publisher.channel)
    t.is(connection, state.publisher.connection)

    await updaterPublisherCore.append(Buffer.from('updater-before-world-close'))
    t.alike(
      await bounded('updater replication', updaterReaderCore.get(0)),
      Buffer.from('updater-before-world-close')
    )
    await publisherNetwork.destroy()
    t.ok(!updaterConnections[0].destroyed && !updaterConnections[1].destroyed)
    await updaterPublisherCore.append(Buffer.from('updater-after-world-close'))
    t.alike(
      await bounded('updater after world close', updaterReaderCore.get(1)),
      Buffer.from('updater-after-world-close')
    )

    await closeAll([updaterPublisherSwarm, updaterReaderSwarm])
    t.is(readerNetwork.swarm.destroyed, false)
  } finally {
    await closeAll([
      publisherNetwork,
      readerNetwork,
      updaterPublisherDiscovery,
      updaterReaderDiscovery,
      updaterPublisherSwarm,
      updaterReaderSwarm
    ])
    await closeAll([
      updaterReaderCore,
      updaterPublisherCore,
      updaterReaderStore,
      updaterPublisherStore
    ])
    await closeAll([reader, publisher])
    await bounded('testnet teardown', testnet.destroy(), 5000)
  }
})
