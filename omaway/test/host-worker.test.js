const { test } = require('brittle')
const os = require('bare-os')
const path = require('bare-path')
const App = require('../app')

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
    [HOST_MESSAGE_TYPES.BLE_CONNECTED, { omaId }],
    [HOST_MESSAGE_TYPES.BLE_DISCONNECTED, { omaId }],
    [HOST_MESSAGE_TYPES.OMA_EVENT, { frame }]
  ]

  for (const [type, payload] of cases) {
    const decoded = decodeHostMessage(encodeHostMessage(type, payload))
    t.is(decoded.type, type)
    t.alike(decoded.payload, payload)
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
    [WORKER_MESSAGE_TYPES.WORKER_MESSAGE, { text: 'hello from worker' }],
    [WORKER_MESSAGE_TYPES.ROUTE_RESULT, { frame }]
  ]

  for (const [type, payload] of cases) {
    const decoded = decodeWorkerMessage(encodeWorkerMessage(type, payload))
    t.is(decoded.type, type)
    t.alike(decoded.payload, payload)
  }
})

test('mock oma event round-trips through the bare worker', { timeout: 10000 }, async (t) => {
  const app = new App({
    dir: path.join(os.tmpdir(), `omaway-host-worker-${Date.now()}`),
    app: null,
    updates: false,
    version: '0.1.1',
    upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
    name: 'omaway'
  })
  const frame = validInteractionRequest()
  const omaId = '000102030405060708090a0b0c0d0e0f'
  let routed

  try {
    await app.ready()
    t.is(app.pipe.frameBits, 16, 'host ipc uses 16-bit transport frames')
    const connected = waitForValue(app, 'message', `ble connected: ${omaId}`, 3000)
    app.bleConnected(omaId)
    t.is(await connected, `ble connected: ${omaId}`)
    const routeResult = waitForEvent(app, 'route-result', 3000)
    app.forwardOmaEvent(frame)
    routed = await routeResult
    const disconnected = waitForValue(app, 'message', `ble disconnected: ${omaId}`, 3000)
    app.bleDisconnected(omaId)
    t.is(await disconnected, `ble disconnected: ${omaId}`)
  } catch (error) {
    t.fail(error.message)
    return
  } finally {
    await app.close()
  }

  t.alike(routed, frame)
})

function waitForEvent(emitter, event, timeout) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error(`${event} did not arrive`)), timeout)

    emitter.once(event, (value) => {
      clearTimeout(timer)
      resolve(value)
    })
    emitter.once('error', (error) => {
      clearTimeout(timer)
      reject(error)
    })
  })
}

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

function expectProtocolError(t, operation, code) {
  try {
    operation()
    t.fail(`message was accepted instead of ${code}`)
  } catch (error) {
    t.is(error.code, code)
  }
}
