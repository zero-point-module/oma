const { test } = require('brittle')

class EventEmitter {
  constructor() {
    this.listeners = new Map()
  }
  on(name, listener) {
    const listeners = this.listeners.get(name) || []
    listeners.push(listener)
    this.listeners.set(name, listeners)
  }
  off(name, listener) {
    this.listeners.set(
      name,
      (this.listeners.get(name) || []).filter((candidate) => candidate !== listener)
    )
  }
  emit(name) {
    for (const listener of this.listeners.get(name) || []) listener()
  }
  listenerCount(name) {
    return (this.listeners.get(name) || []).length
  }
}
const { createPublisherWorldLog, createReaderWorldLog } = require('../lib/world-log')
const { createInteractionResultFrame, createWorldEventFrame } = require('../lib/frame-factory')
const { decodeFrame } = require('../lib/protocol-codec')
const { RESULTS, WORLD_EVENTS } = require('../lib/protocol-constants')

const oma = Buffer.alloc(16, 1)
const other = Buffer.alloc(16, 2)

class Core extends EventEmitter {
  constructor(writable, blocks = []) {
    super()
    this.writable = writable
    this.blocks = blocks.map(Buffer.from)
    this.appendCalls = 0
  }
  get length() {
    return this.blocks.length
  }
  get(index) {
    return Promise.resolve(this.blocks[index])
  }
  update() {
    return Promise.resolve()
  }
  append(block) {
    this.appendCalls++
    this.blocks.push(Buffer.from(block))
    this.emit('append')
    return Promise.resolve()
  }
}

function result({ destinationId = oma, result = RESULTS.ACCEPTED, response = 1 } = {}) {
  return createInteractionResultFrame({
    messageId: Buffer.alloc(8, response),
    sourceId: other,
    destinationId,
    requestSourceId: oma,
    requestMessageId: Buffer.alloc(8, 9),
    result
  })
}

function publisher(core, options = {}) {
  return createPublisherWorldLog({
    core,
    connectedOmaId: oma,
    createWorldEventFrame,
    deliverWorldEvent: () => Promise.resolve(),
    onAuditError: () => {},
    onInvalidBlock: () => {},
    ...options
  })
}

test('publisher stores exact canonical mood boost bytes with sequence one', async (t) => {
  const core = new Core(true)
  const log = publisher(core)
  await log.ready()
  const outcome = await log.appendMoodBoost()
  t.is(core.length, 1)
  t.alike(core.blocks[0], outcome.frame)
  t.is(decodeFrame(core.blocks[0]).payload.sequence, 1n)
  await log.close()
})

test('accepted results are local, canonical, and idempotent across restart', async (t) => {
  const core = new Core(true)
  let log = publisher(core)
  await log.ready()
  const frame = result()
  t.alike(await log.appendAcceptedResult(frame), { appended: true })
  t.alike(core.blocks[0], frame)
  t.alike(await log.appendAcceptedResult(result({ response: 2 })), {
    appended: false,
    reason: 'DUPLICATE_INTERACTION'
  })
  await log.close()
  log = publisher(core)
  await log.ready()
  t.alike(await log.appendAcceptedResult(frame), {
    appended: false,
    reason: 'DUPLICATE_INTERACTION'
  })
  t.alike(await log.appendAcceptedResult(result({ destinationId: other })), {
    appended: false,
    reason: 'NOT_LOCAL_RESULT'
  })
  await t.exception(log.appendAcceptedResult(result({ result: RESULTS.REJECTED })))
  await t.exception(log.appendAcceptedResult(Buffer.from('bad')))
  await log.close()
})

test('publisher copies accepted-result bytes before queued append work', async (t) => {
  const core = new Core(true)
  const log = publisher(core)
  await log.ready()
  const frame = result()
  const expected = Buffer.from(frame)
  const appending = log.appendAcceptedResult(frame)
  frame.fill(0)
  t.alike(await appending, { appended: true })
  t.alike(core.blocks[0], expected)
  await log.close()
})

test('append failure does not commit accepted-result idempotency', async (t) => {
  const core = new Core(true)
  const original = core.append.bind(core)
  let fail = true
  core.append = (frame) => {
    if (fail) {
      fail = false
      throw new Error('disk')
    }
    return original(frame)
  }
  const log = publisher(core)
  await log.ready()
  await t.exception(log.appendAcceptedResult(result()), /disk/)
  t.alike(await log.appendAcceptedResult(result()), { appended: true })
  await log.close()
})

test('world sequence remains exact, ignores audit blocks, serializes, and exhausts', async (t) => {
  const near = 0x001fffffffffffffn
  const core = new Core(true, [
    createWorldEventFrame({ sequence: near, eventType: WORLD_EVENTS.MOOD_BOOST }),
    result()
  ])
  const sequences = []
  const log = publisher(core, {
    createWorldEventFrame(options) {
      sequences.push(options.sequence)
      return createWorldEventFrame(options)
    }
  })
  await log.ready()
  await Promise.all([log.appendMoodBoost(), log.appendMoodBoost()])
  t.alike(sequences, [0x0020000000000000n, 0x0020000000000001n])
  await log.close()

  const maxCore = new Core(true, [
    createWorldEventFrame({ sequence: 0xfffffffffffffffen, eventType: WORLD_EVENTS.MOOD_BOOST })
  ])
  let constructed = 0
  const maxLog = publisher(maxCore, {
    createWorldEventFrame(options) {
      constructed++
      return createWorldEventFrame(options)
    }
  })
  await maxLog.ready()
  await maxLog.appendMoodBoost()
  const length = maxCore.length
  await t.exception(maxLog.appendMoodBoost(), { code: 'WORLD_SEQUENCE_EXHAUSTED' })
  t.is(maxCore.length, length)
  t.is(constructed, 1)
  await maxLog.close()
})

test('publisher shares concurrent ready work without double-indexing accepted results', async (t) => {
  const core = new Core(true, [result()])
  const invalid = []
  const log = publisher(core, { onInvalidBlock: (error) => invalid.push(error) })
  await Promise.all([log.ready(), log.ready()])
  t.is(invalid.length, 0)
  t.alike(await log.appendAcceptedResult(result({ response: 2 })), {
    appended: false,
    reason: 'DUPLICATE_INTERACTION'
  })
  await log.close()
})

test('reader exposes no writer and validates, indexes, and delivers live blocks once', async (t) => {
  const core = new Core(false, [result(), Buffer.from('bad')])
  core.append = () => {
    throw new Error('reader append invoked')
  }
  const delivered = []
  const invalid = []
  const log = createReaderWorldLog({
    core,
    deliverWorldEvent: (frame) => delivered.push(decodeFrame(frame).payload.sequence),
    onInvalidBlock: (error) => invalid.push(error)
  })
  t.is(log.append, undefined)
  t.is(log.appendMoodBoost, undefined)
  t.is(log.appendAcceptedResult, undefined)
  await log.ready()
  t.is(delivered.length, 0)
  t.is(invalid.length, 1)
  core.blocks.push(createWorldEventFrame({ sequence: 1n, eventType: WORLD_EVENTS.MOOD_BOOST }))
  core.emit('append')
  core.blocks.push(createWorldEventFrame({ sequence: 1n, eventType: WORLD_EVENTS.MOOD_BOOST }))
  core.emit('append')
  core.blocks.push(createWorldEventFrame({ sequence: 3n, eventType: WORLD_EVENTS.MOOD_BOOST }))
  core.emit('append')
  await log.close()
  t.alike(delivered, [1n])
  t.is(core.listenerCount('append'), 0)
})

test('constructors enforce core capability before use', (t) => {
  t.exception(() => publisher(new Core(false)), /writable/)
  t.exception(
    () =>
      createPublisherWorldLog({
        core: new Core(true),
        connectedOmaId: Buffer.alloc(16),
        createWorldEventFrame
      }),
    /nonzero/
  )
  t.exception(
    () =>
      createReaderWorldLog({ core: new Core(true), deliverWorldEvent: () => Promise.resolve() }),
    /read-only/
  )
})
