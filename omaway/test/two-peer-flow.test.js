const { test } = require('brittle')
const fs = require('bare-fs')
const path = require('bare-path')
const createTestnet = require('hyperdht/testnet')
const App = require('../app')
const pkg = require('../package.json')
const createMockOma = require('./helpers/mock-oma')
const { decodeFrame, encodeFrame } = require('../lib/protocol-codec')
const { decodeWorldKey, encodeWorldKey } = require('../lib/world-key')
const { openWorldStore } = require('../lib/world-store')
const {
  ACK_STATUSES,
  DECISIONS,
  FLAGS,
  INTERACTIONS,
  MESSAGE_TYPES,
  PRESENCE,
  RESULTS
} = require('../lib/protocol-constants')

const OMA_A = Buffer.from('000102030405060708090a0b0c0d0e0f', 'hex')
const OMA_B = Buffer.from('101112131415161718191a1b1c1d1e1f', 'hex')
const REQUEST_ID = Buffer.from('0102030405060708', 'hex')
const UPGRADE = 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy'

test(
  'two real App/Bare-worker stacks complete one accepted greet',
  { timeout: 45000 },
  async (t) => {
    const parent = await t.tmp()
    const publisherStorage = path.join(parent, 'publisher')
    const readerStorage = path.join(parent, 'reader')
    const expectedRequest = encodeFrame({
      type: MESSAGE_TYPES.INTERACTION_REQUEST,
      flags: FLAGS.ACK_REQUIRED,
      messageId: REQUEST_ID,
      sourceId: OMA_A,
      destinationId: OMA_B,
      payload: { interactionType: INTERACTIONS.GREET }
    })
    const diagnostics = {
      bootstrap: null,
      publisherMessages: [],
      readerMessages: [],
      errors: [],
      updates: [],
      exits: { publisher: [], reader: [] }
    }
    const mockA = createMockOma({
      omaId: OMA_A,
      name: 'Oma A',
      requestMessageId: REQUEST_ID,
      expectedRemoteOmaId: OMA_B
    })
    const mockB = createMockOma({
      omaId: OMA_B,
      name: 'Oma B',
      decision: DECISIONS.ACCEPT,
      requestMessageId: REQUEST_ID,
      expectedRemoteOmaId: OMA_A,
      expectedRequest
    })
    let testnet = null
    let appA = null
    let appB = null

    let worldKey = null
    let readerWorldKey = null
    let primaryError = null

    t.not(publisherStorage, readerStorage)
    t.not(path.resolve(publisherStorage), path.resolve(readerStorage))

    try {
      testnet = await bounded(
        'testnet ready',
        createTestnet(3, { host: '127.0.0.1' }),
        5000,
        report
      )
      const bootstrap = testnet.bootstrap.map(({ host, port }) => ({ host, port }))
      diagnostics.bootstrap = bootstrap
      t.ok(bootstrap.length > 0)
      for (const address of bootstrap) {
        t.is(address.host, '127.0.0.1')
        t.ok(Number.isInteger(address.port) && address.port >= 1 && address.port <= 65535)
      }

      appA = makeApp('publisher', null, publisherStorage, OMA_A, bootstrap, mockA)
      const publisherReady = observeApp(appA, 'publisher', diagnostics)
      await bounded('publisher app ready', appA.ready(), 7000, report)
      const publisherWorld = await bounded(
        'publisher world-ready',
        publisherReady.worldReady,
        1000,
        report
      )
      worldKey = publisherWorld.worldKey
      t.is(publisherWorld.publisher, true)
      t.is(encodeWorldKey(decodeWorldKey(worldKey)), worldKey)
      t.is(appA.pipe.frameBits, 16)
      t.is(mockA.startCount, 1)
      await bounded(
        'publisher discovery active',
        waitForMessage(
          diagnostics.publisherMessages,
          appA,
          `ble connected: ${OMA_A.toString('hex')}`
        ),
        5000,
        report
      )

      appB = makeApp('reader', decodeWorldKey(worldKey), readerStorage, OMA_B, bootstrap, mockB)
      const readerReady = observeApp(appB, 'reader', diagnostics)
      await bounded('reader app ready', appB.ready(), 7000, report)
      const readerWorld = await bounded('reader world-ready', readerReady.worldReady, 1000, report)
      readerWorldKey = readerWorld.worldKey
      t.is(readerWorld.publisher, false)
      t.is(readerWorldKey, worldKey)
      t.is(appB.pipe.frameBits, 16)
      t.is(mockB.startCount, 1)
      t.not(appA, appB)
      t.not(appA.IPC, appB.IPC)

      const peerA = mockA.waitForFrame((frame) => hasOnlinePeer(frame, OMA_B))
      const peerB = mockB.waitForFrame((frame) => hasOnlinePeer(frame, OMA_A))
      await bounded('real route ready', Promise.all([peerA, peerB]), 10000, report)
      t.is(mockA.frames.filter(({ decoded }) => hasOnlinePeer(decoded, OMA_B)).length, 1)
      t.is(mockB.frames.filter(({ decoded }) => hasOnlinePeer(decoded, OMA_A)).length, 1)

      const localReceived = mockA.waitForFrame((frame) =>
        isAck(frame, OMA_A, REQUEST_ID, ACK_STATUSES.RECEIVED)
      )
      const requestAtB = mockB.waitForFrame(
        (frame) => frame.type === MESSAGE_TYPES.INTERACTION_REQUEST
      )
      const resultAtA = mockA.waitForFrame((frame) => isAcceptedResult(frame, OMA_A))
      const resultAtB = mockB.waitForFrame((frame) => isAcceptedResult(frame, OMA_B))
      await mockA.sendFrame(expectedRequest)
      const [, delivered, acceptedA, acceptedB] = await bounded(
        'accepted greet',
        Promise.all([localReceived, requestAtB, resultAtA, resultAtB]),
        10000,
        report
      )
      t.alike(delivered.bytes, expectedRequest)
      t.is(mockB.decisionCount, 1)
      t.is(mockA.outcomes.length, 1)
      t.is(mockB.outcomes.length, 1)
      const interactionId = Buffer.concat([OMA_A, REQUEST_ID])
      t.alike(mockA.outcomes[0].interactionId, interactionId)
      t.alike(mockB.outcomes[0].interactionId, interactionId)
      t.alike(acceptedA.decoded.payload.requestSourceId, OMA_A)
      t.alike(acceptedB.decoded.payload.requestSourceId, OMA_A)

      const duplicate = mockA.waitForFrame((frame) =>
        isAck(frame, OMA_A, REQUEST_ID, ACK_STATUSES.IGNORED_DUPLICATE)
      )
      await mockA.sendFrame(expectedRequest)
      await bounded('duplicate request ACK', duplicate, 5000, report)
      await negativeWindow(500)
      t.is(
        mockB.frames.filter(({ decoded }) => decoded.type === MESSAGE_TYPES.INTERACTION_REQUEST)
          .length,
        1
      )
      t.is(mockB.decisionCount, 1)
      t.is(mockA.outcomes.length, 1)
      t.is(mockB.outcomes.length, 1)
      t.is(diagnostics.updates.length, 0)
      t.ok(
        !diagnostics.publisherMessages.concat(diagnostics.readerMessages).some(isUpdaterDiagnostic)
      )
    } catch (error) {
      primaryError = error
      t.fail(`${error.message}\n${report()}`)
    } finally {
      mockA.stop()
      mockB.stop()
      await Promise.all([mockA.settle(), mockB.settle()])
      await closeApp(appB, 'reader', diagnostics, report).catch(recordTeardown)
      await closeApp(appA, 'publisher', diagnostics, report).catch(recordTeardown)
      if (testnet) {
        await bounded('testnet destroy', testnet.destroy(), 5000, report).catch(recordTeardown)
      }
    }

    if (primaryError) return
    t.alike(diagnostics.exits.reader, [0])
    t.alike(diagnostics.exits.publisher, [0])
    t.is(mockA.destroyCount, 1)
    t.is(mockB.destroyCount, 1)
    for (const storage of [publisherStorage, readerStorage]) {
      t.ok(fs.statSync(path.join(storage, 'pear-runtime', 'corestore')).isDirectory())
      t.ok(fs.statSync(path.join(storage, 'world', 'corestore')).isDirectory())
    }

    const publisher = await openWorldStore({
      storage: path.join(publisherStorage, 'world', 'corestore'),
      role: 'publisher'
    })
    try {
      t.is(publisher.core.length, 1)
      const block = await publisher.core.get(0)
      const accepted = mockA.outcomes[0].frame
      t.alike(block, accepted)
      const decoded = decodeFrame(block)
      t.is(decoded.type, MESSAGE_TYPES.INTERACTION_RESULT)
      t.is(decoded.payload.result, RESULTS.ACCEPTED)
      t.alike(
        Buffer.concat([decoded.payload.requestSourceId, decoded.payload.requestMessageId]),
        Buffer.concat([OMA_A, REQUEST_ID])
      )
    } finally {
      await publisher.close()
    }

    const reader = await openWorldStore({
      storage: path.join(readerStorage, 'world', 'corestore'),
      role: 'reader',
      worldKey: decodeWorldKey(readerWorldKey)
    })
    try {
      t.is(reader.writable, false)
      t.is(reader.core.length, 1)
      t.alike(await reader.core.get(0), mockA.outcomes[0].frame)
    } finally {
      await reader.close()
    }

    function report() {
      return JSON.stringify({
        ...diagnostics,
        mockA: mockA.diagnostics(),
        mockB: mockB.diagnostics()
      })
    }

    function recordTeardown(error) {
      diagnostics.errors.push(`teardown: ${error.message}`)
      if (!primaryError) t.fail(`${error.message}\n${report()}`)
    }
  }
)

function makeApp(role, world, storage, omaId, bootstrap, mock) {
  return new App({
    dir: storage,
    config: { role, world, oma: omaId.toString('hex'), storage, updates: false, bootstrap },
    app: null,
    updates: false,
    version: pkg.version,
    upgrade: UPGRADE,
    name: 'omaway',
    createBleLink: mock.createBleLink
  })
}

function observeApp(app, label, diagnostics) {
  let resolveWorld
  const worldReady = new Promise((resolve) => (resolveWorld = resolve))
  app.once('world-ready', resolveWorld)
  app.on('message', (message) => diagnostics[`${label}Messages`].push(message))
  app.on('error', (error) => diagnostics.errors.push(`${label}: ${error.message}`))
  app.on('worker-exit', (code) => diagnostics.exits[label].push(code))
  for (const event of ['updating', 'updated', 'update-applied']) {
    app.on(event, () => diagnostics.updates.push(`${label}:${event}`))
  }
  return { worldReady }
}

function waitForMessage(history, emitter, expected) {
  if (history.includes(expected)) return Promise.resolve(expected)
  return new Promise((resolve) => {
    const listener = (message) => {
      if (message !== expected) return
      emitter.off('message', listener)
      resolve(message)
    }
    emitter.on('message', listener)
  })
}

function hasOnlinePeer(frame, omaId) {
  return (
    frame.type === MESSAGE_TYPES.PEER_LIST &&
    frame.payload.peers.some(
      (peer) => peer.omaId.equals(omaId) && peer.presence === PRESENCE.ONLINE
    )
  )
}

function isAck(frame, sourceId, messageId, status) {
  return (
    frame.type === MESSAGE_TYPES.ACK &&
    frame.payload.acknowledgedSourceId.equals(sourceId) &&
    frame.payload.acknowledgedMessageId.equals(messageId) &&
    frame.payload.status === status
  )
}

function isAcceptedResult(frame, destinationId) {
  return (
    frame.type === MESSAGE_TYPES.INTERACTION_RESULT &&
    frame.destinationId.equals(destinationId) &&
    frame.payload.requestSourceId.equals(OMA_A) &&
    frame.payload.requestMessageId.equals(REQUEST_ID) &&
    frame.payload.result === RESULTS.ACCEPTED
  )
}

function isUpdaterDiagnostic(message) {
  return /updater.*(connection|replication)|(?:connection|replication).*updater/i.test(message)
}

function bounded(label, promise, milliseconds, diagnostics) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(
      () => reject(new Error(`${label} timed out after ${milliseconds} ms; ${diagnostics()}`)),
      milliseconds
    )
    Promise.resolve(promise).then(
      (value) => {
        clearTimeout(timer)
        resolve(value)
      },
      (error) => {
        clearTimeout(timer)
        reject(error)
      }
    )
  })
}

function negativeWindow(milliseconds) {
  return new Promise((resolve) => setTimeout(resolve, milliseconds))
}

async function closeApp(app, label, diagnostics, report) {
  if (!app) return
  await bounded(`${label} app close`, app.close(), 5000, report)
  if (diagnostics.exits[label].length !== 1 || diagnostics.exits[label][0] !== 0) {
    throw new Error(`${label} worker did not report one clean exit`)
  }
}
