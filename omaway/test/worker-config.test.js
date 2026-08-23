const { test } = require('brittle')
const {
  decodeWorkerConfig,
  encodeWorkerConfig,
  validateWorkerConfig
} = require('../lib/worker-config')

const storage = '/tmp/omaway-worker-config'

test('worker config serializes a bounded publisher configuration', (t) => {
  const config = { role: 'publisher', world: null, storage, updates: false, oma: null }
  t.alike(decodeWorkerConfig(encodeWorkerConfig(config)), config)
})

test('worker config serializes a reader world key', (t) => {
  const config = { role: 'reader', world: Buffer.alloc(32, 1), storage, updates: true, oma: null }
  t.alike(decodeWorkerConfig(encodeWorkerConfig(config)), config)
})

test('worker config accepts at most 16 loopback bootstrap entries', (t) => {
  const bootstrap = Array.from({ length: 16 }, (_, index) => ({
    host: index % 2 === 0 ? '127.0.0.1' : '::1',
    port: index + 1
  }))
  const config = { role: 'publisher', world: null, storage, updates: false, oma: null, bootstrap }
  t.alike(decodeWorkerConfig(encodeWorkerConfig(config)), config)
  expectInvalid(t, { ...config, bootstrap: [...bootstrap, { host: '127.0.0.1', port: 17 }] })
})

test('worker config rejects non-loopback bootstrap addresses and invalid ports', (t) => {
  const base = { role: 'publisher', world: null, storage, updates: false, oma: null }
  expectInvalid(t, { ...base, bootstrap: [{ host: '8.8.8.8', port: 53 }] })
  expectInvalid(t, { ...base, bootstrap: [{ host: '127.0.0.1', port: 0 }] })
  expectInvalid(t, { ...base, bootstrap: [{ host: '::1', port: 65536 }] })
})

test('worker config rejects unknown fields', (t) => {
  expectInvalid(t, {
    role: 'publisher',
    world: null,
    storage,
    updates: false,
    oma: null,
    publicBootstrap: [{ host: '127.0.0.1', port: 1 }]
  })
})

test('worker config rejects a relative storage path', (t) => {
  expectInvalid(t, {
    role: 'publisher',
    world: null,
    storage: 'relative/storage',
    updates: false,
    oma: null
  })
})

function expectInvalid(t, config) {
  try {
    validateWorkerConfig(config)
    t.fail('invalid worker config was accepted')
  } catch {
    t.pass('invalid worker config was rejected')
  }
}
