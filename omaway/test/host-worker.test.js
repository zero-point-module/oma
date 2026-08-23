const { test } = require('brittle')
const fs = require('bare-fs')
const os = require('bare-os')
const path = require('bare-path')
const Corestore = require('corestore')
const createTestnet = require('hyperdht/testnet')
const { Writable } = require('streamx')
const App = require('../app')
const { decodeFrame } = require('../lib/protocol-codec')
const { ERROR_CODES, MESSAGE_TYPES } = require('../lib/protocol-constants')

test('app exposes host protocol forwarding methods', (t) => {
  const app = new App({
    dir: '/tmp/omaway-host-protocol-api',
    app: null,
    updates: false,
    version: '0.1.1',
    upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
    name: 'omaway'
  })

  t.is(typeof app.bleConnected, 'function')
  t.is(typeof app.bleDisconnected, 'function')
  t.is(typeof app.forwardOmaEvent, 'function')
})

test('app waits for BLE write-result IPC flush before completion', async (t) => {
  const app = new App({
    dir: '/tmp/omaway-host-flush',
    app: null,
    updates: false,
    version: '0.1.1',
    upgrade: '',
    name: 'omaway'
  })
  let flush = null
  let completed = false
  app.pipe = new Writable({
    write(message, callback) {
      flush = callback
    }
  })

  const sending = app._sendAndWait(Buffer.from('result')).then(() => {
    completed = true
  })
  await Promise.resolve()

  t.is(completed, false)
  t.is(typeof flush, 'function')
  flush()
  await sending
  t.is(completed, true)
  app.pipe = null
})

test('host protocol rejects an unknown message type', (t) => {
  let decodeHostMessage

  try {
    ;({ decodeHostMessage } = require('../lib/host-protocol'))
  } catch (error) {
    t.fail(`host protocol is not available: ${error.code}`)
    return
  }

  try {
    decodeHostMessage(Buffer.from('{"type":"unknown","payload":null}'))
    t.fail('unknown host message was accepted')
  } catch (error) {
    t.is(error.code, 'UNKNOWN_MESSAGE_TYPE')
  }
})

test('worker protocol rejects an unknown message type', (t) => {
  let decodeWorkerMessage

  try {
    ;({ decodeWorkerMessage } = require('../lib/worker-protocol'))
  } catch (error) {
    t.fail(`worker protocol is not available: ${error.code}`)
    return
  }

  try {
    decodeWorkerMessage(Buffer.from('{"type":"unknown","payload":null}'))
    t.fail('unknown worker message was accepted')
  } catch (error) {
    t.is(error.code, 'UNKNOWN_MESSAGE_TYPE')
  }
})

test('host and worker protocols reject oversized messages', (t) => {
  const { decodeHostMessage } = require('../lib/host-protocol')
  const { decodeWorkerMessage } = require('../lib/worker-protocol')
  const oversizedPayload = 'x'.repeat(1024)

  expectProtocolError(
    t,
    () =>
      decodeHostMessage(
        Buffer.from(JSON.stringify({ type: 'oma:event', payload: oversizedPayload }))
      ),
    'MESSAGE_TOO_LARGE'
  )
  expectProtocolError(
    t,
    () =>
      decodeWorkerMessage(
        Buffer.from(JSON.stringify({ type: 'route:result', payload: oversizedPayload }))
      ),
    'MESSAGE_TOO_LARGE'
  )
})

test('maximum canonical framing fits both ipc directions', (t) => {
  const { HOST_MESSAGE_TYPES, encodeHostMessage } = require('../lib/host-protocol')
  const { WORKER_MESSAGE_TYPES, encodeWorkerMessage } = require('../lib/worker-protocol')
  const frame = largestPayloadLayoutFrame()
  const maximumFrameBytes = 563

  t.is(frame.length, 188, 'peer list is the largest version 1 payload layout')
  t.ok(encodeHostMessage(HOST_MESSAGE_TYPES.OMA_EVENT, { frame }).length <= 1024)
  t.ok(encodeWorkerMessage(WORKER_MESSAGE_TYPES.BLE_SEND, { operationId: 1, frame }).length <= 1024)
  t.ok(frameEnvelopeBytes(HOST_MESSAGE_TYPES.OMA_EVENT, maximumFrameBytes) <= 1024)
  t.ok(frameEnvelopeBytes(WORKER_MESSAGE_TYPES.BLE_SEND, maximumFrameBytes) <= 1024)
})

test('host and worker protocols reject one byte beyond the ipc bound', (t) => {
  const { decodeHostMessage } = require('../lib/host-protocol')
  const { decodeWorkerMessage } = require('../lib/worker-protocol')
  const oversizedEnvelope = Buffer.alloc(1025)

  expectProtocolError(t, () => decodeHostMessage(oversizedEnvelope), 'MESSAGE_TOO_LARGE')
  expectProtocolError(t, () => decodeWorkerMessage(oversizedEnvelope), 'MESSAGE_TOO_LARGE')
})

test('host protocol round-trips host-to-worker messages', (t) => {
  const {
    HOST_MESSAGE_TYPES,
    decodeHostMessage,
    encodeHostMessage
  } = require('../lib/host-protocol')
  const omaId = '000102030405060708090a0b0c0d0e0f'
  const frame = validInteractionRequest()

  t.is(typeof encodeHostMessage, 'function', 'host encoder is available')
  if (typeof encodeHostMessage !== 'function') return

  const cases = [
    [HOST_MESSAGE_TYPES.APPLY_UPDATE, null],
    [HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST, null],
    [HOST_MESSAGE_TYPES.SHUTDOWN, null],
    [HOST_MESSAGE_TYPES.BLE_CONNECTED, { omaId }],
    [HOST_MESSAGE_TYPES.BLE_DISCONNECTED, { omaId }],
    [HOST_MESSAGE_TYPES.OMA_EVENT, { frame }],
    [HOST_MESSAGE_TYPES.BLE_WRITE_RESULT, { operationId: 1, ok: true }],
    [
      HOST_MESSAGE_TYPES.BLE_WRITE_RESULT,
      { operationId: 0xffffffff, ok: false, error: 'x'.repeat(64) }
    ]
  ]

  for (const [type, payload] of cases) {
    const decoded = decodeHostMessage(encodeHostMessage(type, payload))
    t.is(decoded.type, type)
    t.alike(decoded.payload, payload)
  }
})

test('world mood-boost host IPC is null-only', (t) => {
  const {
    HOST_MESSAGE_TYPES,
    encodeHostMessage,
    decodeHostMessage
  } = require('../lib/host-protocol')
  t.alike(decodeHostMessage(encodeHostMessage(HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST)), {
    type: HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST,
    payload: null
  })
  expectProtocolError(
    t,
    () => encodeHostMessage(HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST, {}),
    'MALFORMED_PAYLOAD'
  )
})

test('worker shutdown IPC validates the null request and exit code', (t) => {
  const {
    HOST_MESSAGE_TYPES,
    encodeHostMessage,
    decodeHostMessage
  } = require('../lib/host-protocol')
  const {
    WORKER_MESSAGE_TYPES,
    encodeWorkerMessage,
    decodeWorkerMessage
  } = require('../lib/worker-protocol')
  t.alike(decodeHostMessage(encodeHostMessage(HOST_MESSAGE_TYPES.SHUTDOWN)), {
    type: HOST_MESSAGE_TYPES.SHUTDOWN,
    payload: null
  })
  expectProtocolError(
    t,
    () => encodeHostMessage(HOST_MESSAGE_TYPES.SHUTDOWN, {}),
    'MALFORMED_PAYLOAD'
  )
  for (const exitCode of [0, 255]) {
    t.alike(
      decodeWorkerMessage(
        encodeWorkerMessage(WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE, { exitCode })
      ),
      { type: WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE, payload: { exitCode } }
    )
  }
  for (const exitCode of [-1, 256, 1.5, '0']) {
    expectProtocolError(
      t,
      () => encodeWorkerMessage(WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE, { exitCode }),
      'MALFORMED_PAYLOAD'
    )
  }
})

test('App moodBoost rejects reader before IPC and publisher waits for drain', async (t) => {
  const reader = new App({
    dir: '/tmp/reader',
    config: { role: 'reader', world: 'x', storage: '/tmp/reader', updates: false },
    app: null,
    updates: false,
    version: '1',
    upgrade: '',
    name: 'omaway'
  })
  let sent = false
  reader._sendAndWait = () => {
    sent = true
    return Promise.resolve()
  }
  await t.exception(reader.moodBoost(), { code: 'PUBLISHER_ONLY' })
  t.is(sent, false)

  const publisher = new App({
    dir: '/tmp/publisher',
    config: { role: 'publisher', world: null, storage: '/tmp/publisher', updates: false },
    app: null,
    updates: false,
    version: '1',
    upgrade: '',
    name: 'omaway'
  })
  let message
  publisher._sendAndWait = (value) => {
    message = value
    return Promise.resolve('drained')
  }
  t.is(await publisher.moodBoost(), 'drained')
  const { HOST_MESSAGE_TYPES, decodeHostMessage } = require('../lib/host-protocol')
  t.alike(decodeHostMessage(message), { type: HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST, payload: null })
})

test('BLE IPC rejects invalid operation IDs and result shapes', (t) => {
  const { HOST_MESSAGE_TYPES, encodeHostMessage } = require('../lib/host-protocol')
  const { WORKER_MESSAGE_TYPES, encodeWorkerMessage } = require('../lib/worker-protocol')
  const frame = validInteractionRequest()

  for (const operationId of [0, -1, 0x100000000, 1.5, '1']) {
    expectProtocolError(
      t,
      () => encodeWorkerMessage(WORKER_MESSAGE_TYPES.BLE_SEND, { operationId, frame }),
      'MALFORMED_PAYLOAD'
    )
  }
  for (const payload of [
    { operationId: 1, ok: true, error: 'extra' },
    { operationId: 1, ok: false },
    { operationId: 1, ok: false, error: 'é'.repeat(33) }
  ]) {
    expectProtocolError(
      t,
      () => encodeHostMessage(HOST_MESSAGE_TYPES.BLE_WRITE_RESULT, payload),
      'MALFORMED_PAYLOAD'
    )
  }
})

test('worker protocol round-trips worker-to-host messages', (t) => {
  const {
    WORKER_MESSAGE_TYPES,
    decodeWorkerMessage,
    encodeWorkerMessage
  } = require('../lib/worker-protocol')
  const frame = validInteractionRequest()

  t.is(typeof encodeWorkerMessage, 'function', 'worker encoder is available')
  if (typeof encodeWorkerMessage !== 'function') return

  const cases = [
    [WORKER_MESSAGE_TYPES.PEAR_UPDATING, null],
    [WORKER_MESSAGE_TYPES.PEAR_UPDATED, null],
    [WORKER_MESSAGE_TYPES.PEAR_UPDATE_APPLIED, null],
    [WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE, { exitCode: 0 }],
    [WORKER_MESSAGE_TYPES.WORKER_MESSAGE, { text: 'hello from worker' }],
    [WORKER_MESSAGE_TYPES.BLE_SEND, { operationId: 1, frame }],
    [
      WORKER_MESSAGE_TYPES.WORLD_READY,
      { worldKey: require('../lib/world-key').encodeWorldKey(Buffer.alloc(32, 1)), publisher: true }
    ],
    [WORKER_MESSAGE_TYPES.STARTUP_ERROR, { code: 'STORAGE_IN_USE', detail: 'storage is active' }],
    [
      WORKER_MESSAGE_TYPES.STARTUP_ERROR,
      { code: 'STORAGE_OPEN_TIMEOUT', detail: 'storage timed out' }
    ],
    [WORKER_MESSAGE_TYPES.STARTUP_ERROR, { code: 'STORAGE_OPEN_FAILED', detail: 'storage failed' }]
  ]

  for (const [type, payload] of cases) {
    const decoded = decodeWorkerMessage(encodeWorkerMessage(type, payload))
    t.is(decoded.type, type)
    t.alike(decoded.payload, payload)
  }
})

test('app waits for worker world readiness before BLE starts', { timeout: 10000 }, async (t) => {
  const storage = path.join(os.tmpdir(), `omaway-ready-${Date.now()}`)
  const order = []
  const app = new App({
    dir: storage,
    config: { role: 'publisher', world: null, oma: null, storage, updates: false },
    app: null,
    updates: false,
    version: '0.1.1',
    upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
    name: 'omaway',
    createBleLink: () => ({
      start() {
        order.push('ble')
      },
      destroy() {}
    })
  })
  app.once('world-ready', () => order.push('world'))

  try {
    t.is(app.bleLink, null)
    await app.ready()
    t.alike(order, ['world', 'ble'])
  } finally {
    await app.close()
  }
})

test(
  'storage contention rejects readiness before BLE or network startup',
  { timeout: 10000 },
  async (t) => {
    const storage = path.join(os.tmpdir(), `omaway-contention-${Date.now()}`)
    const store = new Corestore(path.join(storage, 'pear-runtime', 'corestore'))
    let bleCreated = false
    const app = new App({
      dir: storage,
      config: { role: 'publisher', world: null, oma: null, storage, updates: false },
      app: null,
      updates: false,
      version: '0.1.1',
      upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
      name: 'omaway',
      createBleLink: () => {
        bleCreated = true
        return { start() {}, destroy() {} }
      }
    })

    try {
      await store.ready()
      try {
        await app.ready()
        t.fail('contended storage was opened')
      } catch (error) {
        t.is(error.code, 'STORAGE_IN_USE')
      }
      t.is(bleCreated, false)
    } finally {
      await app.close().catch(() => {})
      await store.close()
    }
  }
)

test(
  'world-store contention closes the updater store and rejects startup',
  { timeout: 10000 },
  async (t) => {
    const storage = path.join(os.tmpdir(), `omaway-world-contention-${Date.now()}`)
    const updaterPath = path.join(storage, 'pear-runtime', 'corestore')
    const worldLock = new Corestore(path.join(storage, 'world', 'corestore'))
    let bleCreated = false
    const app = new App({
      dir: storage,
      config: { role: 'publisher', world: null, oma: null, storage, updates: false },
      app: null,
      updates: false,
      version: '0.1.1',
      upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
      name: 'omaway',
      createBleLink: () => {
        bleCreated = true
        return { start() {}, destroy() {} }
      }
    })

    try {
      await worldLock.ready()
      try {
        await app.ready()
        t.fail('contended world storage was opened')
      } catch (error) {
        t.is(error.code, 'STORAGE_IN_USE')
      }
      t.is(bleCreated, false)
    } finally {
      await app.close().catch(() => {})
      await worldLock.close()
    }

    const updaterProbe = new Corestore(updaterPath)
    try {
      await updaterProbe.ready()
      t.pass('updater store lock was released after world startup failure')
    } finally {
      await updaterProbe.close()
    }
  }
)

test('storage open failure rejects readiness before BLE startup', { timeout: 10000 }, async (t) => {
  const parent = await t.tmp()
  const storage = path.join(parent, 'not-a-directory')
  fs.writeFileSync(storage, 'blocked')
  let bleCreated = false
  const app = new App({
    dir: storage,
    config: { role: 'publisher', world: null, oma: null, storage, updates: false },
    app: null,
    updates: false,
    version: '0.1.1',
    upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
    name: 'omaway',
    createBleLink: () => {
      bleCreated = true
      return { start() {}, destroy() {} }
    }
  })

  try {
    await app.ready()
    t.fail('invalid storage was opened')
  } catch (error) {
    t.is(error.code, 'STORAGE_OPEN_FAILED')
  } finally {
    await app.close().catch(() => {})
  }
  t.is(bleCreated, false)
})

test(
  'unknown local request returns a canonical BLE destination error',
  { timeout: 10000 },
  async (t) => {
    const testnet = await createTestnet(3, { host: '127.0.0.1' })
    const bootstrap = testnet.bootstrap.map(({ host, port }) => ({ host, port }))
    const storage = path.join(os.tmpdir(), `omaway-host-worker-${Date.now()}`)
    let actualFrame
    let resolveWrite
    const write = new Promise((resolve) => {
      resolveWrite = resolve
    })
    const app = new App({
      dir: storage,
      config: { role: 'publisher', world: null, oma: null, storage, updates: false, bootstrap },
      app: null,
      updates: false,
      version: '0.1.1',
      upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
      name: 'omaway',
      createBleLink: () => ({
        start() {},
        destroy() {},
        sendFrame(frame) {
          actualFrame = Buffer.from(frame)
          resolveWrite()
          return Promise.resolve()
        }
      })
    })
    const frame = validInteractionRequest()
    const omaId = '000102030405060708090a0b0c0d0e0f'

    try {
      await app.ready()
      t.is(app.pipe.frameBits, 16, 'host ipc uses 16-bit transport frames')
      const connected = waitForValue(app, 'message', `ble connected: ${omaId}`, 3000)
      app.bleConnected(omaId)
      t.is(await connected, `ble connected: ${omaId}`)
      app.forwardOmaEvent(frame)
      await write
      const request = decodeFrame(frame)
      const response = decodeFrame(actualFrame)
      t.is(response.type, MESSAGE_TYPES.ERROR)
      t.is(response.payload.errorCode, ERROR_CODES.DESTINATION_UNAVAILABLE)
      t.alike(response.payload.relatedSourceId, request.sourceId)
      t.alike(response.payload.relatedMessageId, request.messageId)
      const disconnected = waitForValue(app, 'message', `ble disconnected: ${omaId}`, 3000)
      app.bleDisconnected(omaId)
      t.is(await disconnected, `ble disconnected: ${omaId}`)
    } catch (error) {
      t.fail(error.message)
      return
    } finally {
      await app.close()
      await testnet.destroy()
    }
  }
)

function waitForValue(emitter, event, expected, timeout) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      emitter.off(event, onvalue)
      reject(new Error(`${event} did not contain ${expected}`))
    }, timeout)

    function onvalue(value) {
      if (value !== expected) return
      clearTimeout(timer)
      emitter.off(event, onvalue)
      resolve(value)
    }

    emitter.on(event, onvalue)
  })
}

function validInteractionRequest() {
  return Buffer.from(
    '4f4d0110010000000100000001000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f000101371e03fa',
    'hex'
  )
}

function largestPayloadLayoutFrame() {
  const { encodeFrame } = require('../lib/protocol-codec')
  const peers = []

  for (let index = 0; index < 8; index++) {
    peers.push({ omaId: Buffer.alloc(16, index + 1), presence: 1 })
  }

  return encodeFrame({
    version: 1,
    type: 0x03,
    flags: 0x01,
    messageId: Buffer.alloc(8, 1),
    sourceId: Buffer.alloc(16),
    destinationId: Buffer.alloc(16, 1),
    payload: { peers }
  })
}

function frameEnvelopeBytes(type, frameBytes) {
  return Buffer.from(
    JSON.stringify({ type, payload: { frame: Buffer.alloc(frameBytes).toString('base64') } })
  ).length
}

function expectProtocolError(t, operation, code) {
  try {
    operation()
    t.fail(`message was accepted instead of ${code}`)
  } catch (error) {
    t.is(error.code, code)
  }
}
