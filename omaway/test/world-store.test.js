const { test } = require('brittle')
const { openWorldStore } = require('../lib/world-store')

test('publisher creates a writable world core', async (t) => {
  const storage = await t.tmp()
  const world = await openWorldStore({ storage, role: 'publisher' })

  try {
    t.is(world.key.byteLength, 32)
    t.is(world.discoveryKey.byteLength, 32)
    t.is(world.writable, true)
    t.is(world.core.writable, true)
  } finally {
    await world.close()
  }
})

test('publisher keeps its key after a full restart', async (t) => {
  const storage = await t.tmp()
  const first = await openWorldStore({ storage, role: 'publisher' })
  const key = Buffer.from(first.key)
  await first.close()

  const second = await openWorldStore({ storage, role: 'publisher' })

  try {
    t.alike(second.key, key)
  } finally {
    await second.close()
  }
})

test('reader opens the supplied key without write access', async (t) => {
  const publisherStorage = await t.tmp()
  const readerStorage = await t.tmp()
  const publisher = await openWorldStore({ storage: publisherStorage, role: 'publisher' })
  const key = Buffer.from(publisher.key)
  await publisher.close()

  const reader = await openWorldStore({ storage: readerStorage, role: 'reader', worldKey: key })

  try {
    t.alike(reader.key, key)
    t.is(reader.writable, false)
    t.is(reader.core.writable, false)
  } finally {
    await reader.close()
  }
})

test('different storage creates a different publisher key', async (t) => {
  const storageA = await t.tmp()
  const storageB = await t.tmp()
  const worldA = await openWorldStore({ storage: storageA, role: 'publisher' })
  const worldB = await openWorldStore({ storage: storageB, role: 'publisher' })

  try {
    t.not(worldA.key.toString('hex'), worldB.key.toString('hex'))
  } finally {
    await worldA.close()
    await worldB.close()
  }
})

test('reader append fails because the core is read-only', async (t) => {
  const publisherStorage = await t.tmp()
  const readerStorage = await t.tmp()
  const publisher = await openWorldStore({ storage: publisherStorage, role: 'publisher' })
  const key = Buffer.from(publisher.key)
  await publisher.close()

  const reader = await openWorldStore({ storage: readerStorage, role: 'reader', worldKey: key })

  try {
    t.is(reader.core.writable, false)
    await t.exception(reader.core.append(Buffer.from('x')), { code: 'SESSION_NOT_WRITABLE' })
  } finally {
    await reader.close()
  }
})

test('reader requires one exact 32-byte Buffer key', async (t) => {
  const missingStorage = await t.tmp()
  const shortStorage = await t.tmp()
  const longStorage = await t.tmp()
  const arrayStorage = await t.tmp()

  await t.exception(openWorldStore({ storage: missingStorage, role: 'reader' }), /exactly 32 bytes/)
  await t.exception(
    openWorldStore({ storage: shortStorage, role: 'reader', worldKey: Buffer.alloc(31) }),
    /exactly 32 bytes/
  )
  await t.exception(
    openWorldStore({ storage: longStorage, role: 'reader', worldKey: Buffer.alloc(33) }),
    /exactly 32 bytes/
  )
  await t.exception(
    openWorldStore({ storage: arrayStorage, role: 'reader', worldKey: new Uint8Array(32) }),
    /exactly 32 bytes/
  )
})

test('world store validates the role before it opens storage', async (t) => {
  await t.exception(
    openWorldStore({ storage: null, role: 'invalid' }),
    /Role must be publisher or reader/
  )
})

test('close is idempotent', async (t) => {
  const storage = await t.tmp()
  const world = await openWorldStore({ storage, role: 'publisher' })

  const first = world.close()
  const second = world.close()

  t.is(first, second)
  await first
  await world.close()
})

test('close attempts every owned resource after an earlier close error', async (t) => {
  const storage = await t.tmp()
  const world = await openWorldStore({ storage, role: 'publisher' })
  const originalCoreClose = world.core.close.bind(world.core)
  const originalSessionClose = world.session.close.bind(world.session)
  const originalStoreClose = world.store.close.bind(world.store)
  const calls = []

  world.core.close = async () => {
    calls.push('core')
    await originalCoreClose()
    throw new Error('core close failed')
  }
  world.session.close = async () => {
    calls.push('session')
    await originalSessionClose()
  }
  world.store.close = async () => {
    calls.push('store')
    await originalStoreClose()
  }

  await t.exception(world.close(), /core close failed/)
  t.alike(calls, ['core', 'session', 'store'])
})
