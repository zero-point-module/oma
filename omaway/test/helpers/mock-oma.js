const { FragmentReassembler, fragmentFrame } = require('../../lib/ble-codec')
const { decodeFrame, encodeFrame } = require('../../lib/protocol-codec')
const { createAckFrame } = require('../../lib/frame-factory')
const {
  ACK_STATUSES,
  DECISIONS,
  FLAGS,
  MESSAGE_TYPES,
  PRESENCE
} = require('../../lib/protocol-constants')

module.exports = function createMockOma({
  omaId,
  name,
  decision = DECISIONS.ACCEPT,
  requestMessageId,
  expectedRemoteOmaId = null,
  expectedRequest = null,
  onDiagnostic = () => {}
}) {
  const frames = []
  const fragments = []
  const outcomes = []
  const listeners = new Set()
  const pending = new Set()
  let inboundTransferId = 1
  let outboundTransferId = 0x8000
  let omaMessageId = 1n
  let callbacks = null
  let accepting = true
  let startCount = 0
  let destroyCount = 0
  let connected = false
  let destroyed = false
  let decisionCount = 0
  let requestHandled = false

  const api = {
    createBleLink,
    sendFrame: sendOmaFrame,
    waitForFrame,
    stop() {
      accepting = false
    },
    settle() {
      return Promise.allSettled([...pending])
    },
    frames,
    fragments,
    outcomes,
    get startCount() {
      return startCount
    },
    get destroyCount() {
      return destroyCount
    },
    get connected() {
      return connected
    },
    get destroyed() {
      return destroyed
    },
    get decisionCount() {
      return decisionCount
    },
    diagnostics() {
      return {
        name,
        startCount,
        destroyCount,
        connected,
        destroyed,
        decisionCount,
        types: frames.map(({ decoded }) => decoded.typeName),
        frameHex: frames.map(({ bytes }) => bytes.toString('hex')),
        fragments: fragments.map(({ direction, transferId, index, count }) => ({
          direction,
          transferId,
          index,
          count
        }))
      }
    }
  }

  return api

  function createBleLink(options) {
    callbacks = options
    return {
      start() {
        startCount++
        queueMicrotask(() => {
          if (destroyed) return
          connected = true
          callbacks.onState({ state: 'connected', omaId: omaId.toString('hex') })
        })
      },
      sendFrame(frame) {
        const bytes = validateRoundTrip(frame, 'worker', outboundTransferId++)
        const decoded = decodeFrame(bytes)
        const entry = { bytes, decoded }
        frames.push(entry)
        if (decoded.type === MESSAGE_TYPES.INTERACTION_RESULT) recordOutcome(decoded, bytes)
        notify(entry)
        onDiagnostic({ name, direction: 'worker', decoded, bytes })

        // Physical completion is this promise. Logical responses are deliberately
        // deferred to a later turn, after App reports the write result to the worker.
        const response = deferTurns(3).then(async () => {
          try {
            if (accepting) await respond(decoded, bytes)
          } catch (error) {
            callbacks.onError(error)
          }
        })
        pending.add(response)
        response.finally(() => pending.delete(response))
      },
      destroy() {
        if (destroyed) return
        destroyed = true
        connected = false
        destroyCount++
      }
    }
  }

  async function respond(decoded, bytes) {
    if (
      decoded.type !== MESSAGE_TYPES.ACK &&
      decoded.type !== MESSAGE_TYPES.ERROR &&
      (decoded.flags & FLAGS.ACK_REQUIRED) !== 0
    ) {
      await sendOmaFrame(
        createAckFrame({
          messageId: nextMessageId(),
          sourceId: omaId,
          destinationId: decoded.sourceId,
          relatedFrame: decoded,
          status: ACK_STATUSES.APPLIED
        })
      )
    }

    if (decoded.type === MESSAGE_TYPES.PEER_LIST && expectedRemoteOmaId) {
      const route = decoded.payload.peers.find(
        (peer) => peer.omaId.equals(expectedRemoteOmaId) && peer.presence === PRESENCE.ONLINE
      )
      if (route) api.routeReady = true
    }

    if (decoded.type === MESSAGE_TYPES.INTERACTION_REQUEST && expectedRequest && !requestHandled) {
      if (!bytes.equals(expectedRequest)) {
        throw new Error(`${name}: request bytes changed in transit`)
      }
      requestHandled = true
      decisionCount++
      await new Promise((resolve) => setImmediate(resolve))
      await sendOmaFrame(
        encodeFrame({
          type: MESSAGE_TYPES.INTERACTION_DECISION,
          flags: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
          messageId: nextMessageId(),
          sourceId: omaId,
          destinationId: Buffer.alloc(16),
          payload: {
            requestSourceId: decoded.sourceId,
            requestMessageId,
            decision
          }
        })
      )
    }
  }

  function recordOutcome(decoded, bytes) {
    outcomes.push({
      interactionId: Buffer.concat([
        Buffer.from(decoded.payload.requestSourceId),
        Buffer.from(decoded.payload.requestMessageId)
      ]),
      frame: bytes,
      decoded
    })
  }

  function sendOmaFrame(frame) {
    if (!accepting || !callbacks) return
    const bytes = validateRoundTrip(frame, 'oma', inboundTransferId++)
    callbacks.onEvent(bytes)
  }

  function validateRoundTrip(frame, direction, transferId) {
    const bytes = Buffer.from(frame)
    decodeFrame(bytes)
    if (transferId > 0xffff) transferId = 1
    const parts = fragmentFrame(bytes, transferId)
    const reassembler = new FragmentReassembler()
    let result = null
    for (let index = 0; index < parts.length; index++) {
      const part = parts[index]
      fragments.push({
        direction,
        transferId,
        index,
        count: parts.length,
        bytes: Buffer.from(part)
      })
      result = reassembler.push(part) || result
    }
    if (!result || !result.equals(bytes)) {
      throw new Error(`${name}: BLE canonical round-trip mismatch`)
    }
    return bytes
  }

  function nextMessageId() {
    const value = Buffer.alloc(8)
    value.writeBigUInt64BE(omaMessageId++)
    return value
  }

  function waitForFrame(predicate, timeout = 10000) {
    const existing = frames.find((entry) => predicate(entry.decoded, entry.bytes))
    if (existing) return Promise.resolve(existing)
    return new Promise((resolve, reject) => {
      const listener = (entry) => {
        if (!predicate(entry.decoded, entry.bytes)) return
        clearTimeout(timer)
        listeners.delete(listener)
        resolve(entry)
      }
      const timer = setTimeout(() => {
        listeners.delete(listener)
        reject(
          new Error(`${name}: frame predicate timed out; ${JSON.stringify(api.diagnostics())}`)
        )
      }, timeout)
      listeners.add(listener)
    })
  }

  function notify(entry) {
    for (const listener of [...listeners]) listener(entry)
  }
}

function deferTurns(count) {
  return new Promise((resolve) => {
    const next = () => {
      if (--count === 0) return resolve()
      setImmediate(next)
    }
    setImmediate(next)
  })
}
