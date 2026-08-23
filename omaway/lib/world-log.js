const { decodeFrame } = require('./protocol-codec')
const { MESSAGE_TYPES, RESULTS, WORLD_EVENTS } = require('./protocol-constants')

const MAX_WORLD_SEQUENCE = 0xffffffffffffffffn

function createPublisherWorldLog(options) {
  const {
    core,
    connectedOmaId,
    createWorldEventFrame,
    deliverWorldEvent = () => Promise.resolve(),
    onAuditError = () => {},
    onInvalidBlock = () => {}
  } = options

  if (!core || core.writable !== true) throw new Error('publisher world core must be writable')
  if (
    !Buffer.isBuffer(connectedOmaId) ||
    connectedOmaId.length !== 16 ||
    connectedOmaId.every((byte) => byte === 0)
  ) {
    throw new Error('connected Oma id must be exactly 16 nonzero bytes')
  }

  let open = true
  let readyPromise = null
  let closePromise = null
  let appendTail = Promise.resolve()
  let activeDelivery = Promise.resolve()
  let lastWorldSequence = 0n
  const acceptedInteractionIds = new Set()

  function serialize(operation) {
    const result = appendTail.then(operation, operation)
    appendTail = result.catch(() => {})
    return result
  }

  function ready() {
    if (readyPromise) return readyPromise
    readyPromise = (async () => {
      for (let index = 0; index < core.length; index++) {
        const block = await core.get(index)
        try {
          const validated = validateBlock(block, connectedOmaId)
          if (validated.kind === 'accepted') {
            if (!validated.local) throw invalidBlock('accepted result is not for connected Oma')
            if (acceptedInteractionIds.has(validated.interactionKey)) {
              throw invalidBlock('duplicate accepted interaction')
            }
            acceptedInteractionIds.add(validated.interactionKey)
          } else if (validated.sequence > lastWorldSequence) {
            lastWorldSequence = validated.sequence
          }
        } catch (error) {
          reportInvalid(onInvalidBlock, error, { index, block })
        }
      }
    })()
    return readyPromise
  }

  function appendAcceptedResult(frame) {
    if (!open) return Promise.reject(closedError())
    const canonical = Buffer.from(frame)
    return serialize(async () => {
      await ready()
      const validated = validateBlock(canonical, connectedOmaId)
      if (validated.kind !== 'accepted') throw invalidBlock('accepted interaction result required')
      if (!validated.local) return { appended: false, reason: 'NOT_LOCAL_RESULT' }
      if (acceptedInteractionIds.has(validated.interactionKey)) {
        return { appended: false, reason: 'DUPLICATE_INTERACTION' }
      }
      try {
        await core.append(canonical)
      } catch (error) {
        try {
          onAuditError(error, { frame: canonical })
        } catch {}
        throw error
      }
      acceptedInteractionIds.add(validated.interactionKey)
      return { appended: true }
    })
  }

  function appendMoodBoost() {
    if (!open) return Promise.reject(closedError())
    const operation = (async () => {
      const outcome = await serialize(async () => {
        await ready()
        if (lastWorldSequence === MAX_WORLD_SEQUENCE) {
          const error = new Error('world sequence is exhausted')
          error.code = 'WORLD_SEQUENCE_EXHAUSTED'
          throw error
        }
        const sequence = lastWorldSequence + 1n
        const frame = createWorldEventFrame({ sequence, eventType: WORLD_EVENTS.MOOD_BOOST })
        const validated = validateBlock(frame, connectedOmaId)
        if (validated.kind !== 'world' || validated.sequence !== sequence) {
          throw invalidBlock('world event factory returned unexpected frame')
        }
        await core.append(frame)
        lastWorldSequence = sequence
        return { appended: true, frame }
      })
      outcome.delivery = await deliverWorldEvent(outcome.frame)
      return outcome
    })()
    activeDelivery = Promise.all([activeDelivery, operation]).then(
      () => {},
      () => {}
    )
    return operation
  }

  function close() {
    if (closePromise) return closePromise
    open = false
    closePromise = Promise.all([
      readyPromise || Promise.resolve(),
      appendTail,
      activeDelivery
    ]).then(() => {})
    return closePromise
  }

  return { ready, appendAcceptedResult, appendMoodBoost, close }
}

function createReaderWorldLog(options) {
  const { core, deliverWorldEvent = () => Promise.resolve(), onInvalidBlock = () => {} } = options
  if (!core || core.writable !== false) throw new Error('reader world core must be read-only')

  let open = true
  let initialized = false
  let readyPromise = null
  let nextIndex = 0
  let lastWorldSequence = 0n
  let drainTail = Promise.resolve()
  let closePromise = null
  const acceptedInteractionIds = new Set()

  async function processBlock(block, index) {
    try {
      const validated = validateBlock(block)
      if (validated.kind === 'accepted') {
        if (acceptedInteractionIds.has(validated.interactionKey)) {
          throw invalidBlock('duplicate accepted interaction')
        }
        acceptedInteractionIds.add(validated.interactionKey)
        return
      }
      const expected = lastWorldSequence + 1n
      if (validated.sequence !== expected) throw invalidBlock('invalid world sequence')
      await deliverWorldEvent(block)
      lastWorldSequence = validated.sequence
    } catch (error) {
      reportInvalid(onInvalidBlock, error, { index, block })
    }
  }

  async function drain(update) {
    if (update) await core.update()
    const length = core.length
    while (nextIndex < length) {
      const index = nextIndex++
      await processBlock(await core.get(index), index)
    }
  }

  function scheduleDrain() {
    if (!open) return drainTail
    const result = drainTail.then(
      () => drain(true),
      () => drain(true)
    )
    drainTail = result.catch(() => {})
    return result
  }

  function ready() {
    if (readyPromise) return readyPromise
    readyPromise = (async () => {
      await core.update()
      await drain(false)
      if (open) core.on('append', scheduleDrain)
      initialized = true
    })()
    return readyPromise
  }

  function close() {
    if (closePromise) return closePromise
    open = false
    closePromise = (async () => {
      if (readyPromise) await readyPromise
      if (initialized) removeListener(core, 'append', scheduleDrain)
      await drainTail
    })()
    return closePromise
  }

  return { ready, close }
}

function validateBlock(block, connectedOmaId) {
  const frame = decodeFrame(block)
  if (frame.type === MESSAGE_TYPES.WORLD_EVENT) {
    if (frame.payload.eventType !== WORLD_EVENTS.MOOD_BOOST) {
      throw invalidBlock('invalid world event')
    }
    const sequence = frame.payload.sequence
    if (typeof sequence !== 'bigint' || sequence < 0n || sequence > MAX_WORLD_SEQUENCE) {
      throw invalidBlock('invalid world sequence')
    }
    const messageSequence = frame.messageId.readBigUInt64BE(0)
    if (messageSequence !== sequence) throw invalidBlock('world message id does not match sequence')
    return { kind: 'world', sequence }
  }
  if (frame.type === MESSAGE_TYPES.INTERACTION_RESULT) {
    if (frame.payload.result !== RESULTS.ACCEPTED) {
      throw invalidBlock('interaction result is not accepted')
    }
    const interactionKey = Buffer.concat([
      frame.payload.requestSourceId,
      frame.payload.requestMessageId
    ]).toString('hex')
    return {
      kind: 'accepted',
      interactionKey,
      local: connectedOmaId === undefined || frame.destinationId.equals(connectedOmaId)
    }
  }
  throw invalidBlock('message type is not allowed in world log')
}

function invalidBlock(message) {
  const error = new Error(message)
  error.code = 'INVALID_WORLD_BLOCK'
  return error
}

function closedError() {
  const error = new Error('world log is closed')
  error.code = 'WORLD_LOG_CLOSED'
  return error
}

function removeListener(core, name, listener) {
  if (typeof core.off === 'function') core.off(name, listener)
  else core.removeListener(name, listener)
}

function reportInvalid(callback, error, context) {
  try {
    callback(error, context)
  } catch {}
}

module.exports = { createPublisherWorldLog, createReaderWorldLog }
