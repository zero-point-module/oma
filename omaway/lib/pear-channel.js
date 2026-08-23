const c = require('compact-encoding')
const { handshakeEncoding, validateRemoteHandshake } = require('./pear-handshake')
const { decodeFrame } = require('./protocol-codec')
const {
  ACK_STATUSES,
  CAPACITIES,
  FLAGS,
  MESSAGE_TYPES,
  RETRIES,
  TIMEOUTS_MS
} = require('./protocol-constants')
const { requireOppositePeerRoles } = require('./routing-table')

const PROTOCOL = 'oma/1'
const FRAME = 0
const states = new WeakMap()
const reservationOwners = new WeakMap()

class PearDeliveryError extends Error {
  constructor(code, message = String(code)) {
    super(message)
    this.name = 'PearDeliveryError'
    this.code = code
  }
}

function validateRolePair(localHandshake, remoteHandshake) {
  try {
    return requireOppositePeerRoles(localHandshake.publisher, remoteHandshake.publisher)
  } catch (error) {
    if (error?.reason === 'ROLE_CONFLICT') throw new Error('World peer roles conflict')
    throw error
  }
}

function reservePearSend(channel) {
  const state = states.get(channel)
  if (
    !state ||
    state.closed ||
    state.reservations.size + state.pending.size >= CAPACITIES.PEAR_CHANNEL_QUEUE
  ) {
    return null
  }
  const reservation = {}
  state.reservations.add(reservation)
  reservationOwners.set(reservation, channel)
  return reservation
}

function cancelPearSend(reservation) {
  const channel = reservationOwners.get(reservation)
  const state = channel && states.get(channel)
  if (!state || !state.reservations.delete(reservation)) {
    throw new PearDeliveryError('INVALID_RESERVATION')
  }
  reservationOwners.delete(reservation)
}

function commitPearSend(reservation, frame, onComplete) {
  const channel = reservationOwners.get(reservation)
  const state = channel && states.get(channel)
  if (!state || !state.reservations.has(reservation)) {
    throw new PearDeliveryError('INVALID_RESERVATION')
  }
  if (state.closed) {
    state.reservations.delete(reservation)
    reservationOwners.delete(reservation)
    throw new PearDeliveryError('CHANNEL_CLOSED')
  }

  let canonical
  let decoded
  try {
    if (typeof onComplete !== 'function') throw new TypeError('onComplete must be a function')
    canonical = Buffer.from(frame)
    decoded = decodeFrame(canonical)
  } catch (error) {
    state.reservations.delete(reservation)
    reservationOwners.delete(reservation)
    throw error
  }

  state.reservations.delete(reservation)
  reservationOwners.delete(reservation)
  const item = {
    frame: canonical,
    sourceId: Buffer.from(decoded.sourceId),
    messageId: Buffer.from(decoded.messageId),
    ackRequired: (decoded.flags & FLAGS.ACK_REQUIRED) !== 0,
    attempts: 0,
    timer: null,
    generation: 0,
    completed: false,
    onComplete
  }
  if (item.ackRequired) state.pending.add(item)
  sendAttempt(state, item)
}

function sendAttempt(state, item) {
  if (state.closed || item.completed) return
  item.attempts++
  try {
    state.channel.messages[FRAME].send(item.frame)
  } catch (error) {
    complete(state, item, {
      ok: false,
      frame: item.frame,
      code: 'SEND_FAILED',
      error,
      response: null
    })
    return
  }
  if (!item.ackRequired) {
    complete(state, item, { ok: true, frame: item.frame, response: null })
    return
  }
  const generation = ++item.generation
  item.timer = state.setTimer(() => onTimeout(state, item, generation), state.ackTimeout)
}

function onTimeout(state, item, generation) {
  if (state.closed || item.completed || item.generation !== generation) return
  item.timer = null
  if (item.attempts < RETRIES.PEAR_ROUTE + 1) sendAttempt(state, item)
  else {
    complete(state, item, {
      ok: false,
      frame: item.frame,
      code: 'ACK_TIMEOUT',
      error: new PearDeliveryError('ACK_TIMEOUT'),
      response: null
    })
  }
}

function consumeResponse(state, decoded) {
  if (decoded.type !== MESSAGE_TYPES.ACK && decoded.type !== MESSAGE_TYPES.ERROR) return false
  const payload = decoded.payload
  const sourceId =
    decoded.type === MESSAGE_TYPES.ACK ? payload.acknowledgedSourceId : payload.relatedSourceId
  const messageId =
    decoded.type === MESSAGE_TYPES.ACK ? payload.acknowledgedMessageId : payload.relatedMessageId
  const item = [...state.pending].find(
    (candidate) => candidate.sourceId.equals(sourceId) && candidate.messageId.equals(messageId)
  )
  if (!item) return false
  if (
    decoded.type === MESSAGE_TYPES.ACK &&
    decoded.payload.status !== ACK_STATUSES.RECEIVED &&
    decoded.payload.status !== ACK_STATUSES.IGNORED_DUPLICATE
  ) {
    return false
  }

  if (decoded.type === MESSAGE_TYPES.ACK) {
    complete(state, item, { ok: true, frame: item.frame, response: decoded })
  } else {
    const code = decoded.payload.errorCode
    complete(state, item, {
      ok: false,
      frame: item.frame,
      code,
      error: new PearDeliveryError(code, decoded.payload.detail || String(code)),
      response: decoded
    })
  }
  return true
}

function complete(state, item, result) {
  if (item.completed) return
  item.completed = true
  item.generation++
  if (item.timer !== null) {
    state.clearTimer(item.timer)
    item.timer = null
  }
  state.pending.delete(item)
  try {
    item.onComplete(result)
  } catch {}
}

function closeDelivery(state) {
  if (state.closed) return
  state.closed = true
  for (const reservation of state.reservations) reservationOwners.delete(reservation)
  state.reservations.clear()
  for (const item of [...state.pending]) {
    complete(state, item, {
      ok: false,
      frame: item.frame,
      code: 'CHANNEL_CLOSED',
      error: new PearDeliveryError('CHANNEL_CLOSED'),
      response: null
    })
  }
}

function createPearChannel({
  mux,
  localHandshake,
  worldKey,
  onFrame = () => {},
  onReady = () => {},
  onChannelClose = () => {},
  onError = () => {},
  setTimer = setTimeout,
  clearTimer = clearTimeout,
  ackTimeout = TIMEOUTS_MS.PEAR_ROUTE_ACK
}) {
  let channel = null
  const spec = {
    protocol: PROTOCOL,
    unique: true,
    handshake: handshakeEncoding,
    messages: [
      {
        encoding: c.buffer,
        onmessage(frame, receivedChannel) {
          try {
            const decoded = decodeFrame(frame)
            const state = states.get(receivedChannel)
            if (state && consumeResponse(state, decoded)) return
            onFrame(Buffer.from(frame), receivedChannel)
          } catch (error) {
            receivedChannel.close()
            onError(error, receivedChannel)
          }
        }
      }
    ],
    onopen(remoteHandshake, openedChannel) {
      try {
        validateRemoteHandshake(remoteHandshake, worldKey)
        validateRolePair(localHandshake, remoteHandshake)
        if (openedChannel !== channel) throw new Error('oma/1 channel identity mismatch')
        onReady(openedChannel, remoteHandshake)
      } catch (error) {
        openedChannel.close()
        onError(error, openedChannel)
      }
    },
    onclose() {
      const state = states.get(channel)
      if (state) closeDelivery(state)
      try {
        onChannelClose(channel)
      } catch {}
    }
  }
  channel = mux.createChannel(spec)
  if (channel) {
    states.set(channel, {
      channel,
      reservations: new Set(),
      pending: new Set(),
      closed: false,
      setTimer,
      clearTimer,
      ackTimeout
    })
  }
  return channel
}

module.exports = {
  FRAME,
  PROTOCOL,
  PearDeliveryError,
  cancelPearSend,
  commitPearSend,
  createPearChannel,
  reservePearSend,
  validateRolePair
}
