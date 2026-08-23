const { decodeFrame } = require('./protocol-codec')
const { authorizeBleOutput, authorizeLocalFrame, authorizeRemoteFrame } = require('./frame-policy')
const {
  ACK_STATUSES,
  CAPACITIES,
  ERROR_CODES,
  MESSAGE_TYPES,
  PRESENCE
} = require('./protocol-constants')

const GATEWAY_ID = Buffer.alloc(16)

class Router {
  constructor(options = {}) {
    for (const name of [
      'routes',
      'bleDelivery',
      'messageIds',
      'reservePearSend',
      'cancelPearSend',
      'commitPearSend',
      'createAckFrame',
      'createErrorFrame',
      'createPeerListFrame'
    ]) {
      if (
        !options[name] ||
        (name !== 'routes' &&
          name !== 'bleDelivery' &&
          name !== 'messageIds' &&
          typeof options[name] !== 'function')
      ) {
        throw new TypeError(`${name} is required`)
      }
    }
    if (
      typeof options.routes.resolve !== 'function' ||
      typeof options.routes.listPeers !== 'function'
    ) {
      throw new TypeError('routes is invalid')
    }
    if (typeof options.bleDelivery.reserve !== 'function') {
      throw new TypeError('bleDelivery is invalid')
    }
    if (typeof options.messageIds.next !== 'function') throw new TypeError('messageIds is invalid')
    Object.assign(this, options)
    this.onAction = options.onAction || (() => {})
    this.onResult = options.onResult || (() => {})
    this.duplicates = options.duplicates || new Map()
    this.worldState = options.worldState || { lastWorldSequence: 0n }
    if (typeof this.worldState.lastWorldSequence !== 'bigint') {
      this.worldState.lastWorldSequence = 0n
    }
    this.peerListDirty = false
    this.peerListInFlight = false
    this.closed = false
    this.interactionCoordinator = options.interactionCoordinator || null
  }

  receiveLocal(canonicalFrame) {
    const canonical = Buffer.from(canonicalFrame)
    const frame = decodeFrame(canonical)
    const key = duplicateKey(frame)
    if (this.duplicates.has(key)) return this._duplicate(frame, key, 'ble')
    if (this.closed) return rejected(ERROR_CODES.INVALID_STATE)

    let authorization
    try {
      authorization = authorizeLocalFrame(frame, {
        localOmaId: this.bleDelivery.localOmaId,
        routes: this.routes
      })
    } catch (error) {
      return this._reject(frame, error.wireCode || ERROR_CODES.INVALID_STATE, 'ble')
    }
    if (authorization.type === 'HANDLE_LOCAL_DECISION') {
      if (this.interactionCoordinator) {
        return this.interactionCoordinator.receiveLocalDecision({ canonical, frame, key })
      }
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'ble')
    }
    if (authorization.type !== 'SEND_REMOTE') {
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'ble')
    }
    if (frame.type === MESSAGE_TYPES.INTERACTION_REQUEST && this.interactionCoordinator) {
      return this.interactionCoordinator.receiveLocalRequest({
        canonical,
        frame,
        key,
        route: authorization.route
      })
    }

    const pear = this.reservePearSend(authorization.route.channel)
    if (!pear) return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    const ble = this.bleDelivery.reserve()
    if (!ble) {
      this.cancelPearSend(pear)
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    }
    const ack = this._ack(frame, ACK_STATUSES.RECEIVED, 'ble')
    try {
      authorizeBleOutput(decodeFrame(ack), { localOmaId: this.bleDelivery.localOmaId })
    } catch (error) {
      this.cancelPearSend(pear)
      this.bleDelivery.cancel(ble)
      throw error
    }
    this._insert(key)
    let primaryTransferred = false
    try {
      this.commitPearSend(pear, canonical, (result) => this._result('pear', 'frame', key, result))
      primaryTransferred = true
      this.bleDelivery.commit(ble, ack, (result) => this._bleResult('ack', key, result))
    } catch (error) {
      if (!primaryTransferred) {
        this.duplicates.delete(key)
        safeCancel(this.cancelPearSend, pear)
        safeCancel(this.bleDelivery.cancel.bind(this.bleDelivery), ble)
      } else {
        safeCancel(this.bleDelivery.cancel.bind(this.bleDelivery), ble)
        this._result('ble', 'ack', key, { ok: false, code: error.code || 'COMMIT_FAILED' })
      }
      return primaryTransferred
        ? accepted(key, 'SEND_REMOTE')
        : rejected(ERROR_CODES.INTERNAL_ERROR)
    }
    this._action(
      'LOCAL_TO_PEAR',
      key,
      frame,
      authorization.route.channel,
      authorization.route.omaId,
      null
    )
    return accepted(key, 'SEND_REMOTE')
  }

  receiveRemote(canonicalFrame, channel) {
    const canonical = Buffer.from(canonicalFrame)
    const frame = decodeFrame(canonical)
    const key = duplicateKey(frame)
    if (this.duplicates.has(key)) return this._duplicate(frame, key, 'pear', channel)
    if (this.closed) return rejected(ERROR_CODES.INVALID_STATE)
    const route = this.routes.listPeers().find((item) => item.channel === channel)
    if (!route) return this._reject(frame, ERROR_CODES.INVALID_STATE, 'pear', channel)

    if (frame.type === MESSAGE_TYPES.INTERACTION_RESULT) {
      try {
        authorizeRemoteFrame(frame, this._remoteContext(route, channel))
      } catch (error) {
        return this._reject(frame, error.wireCode, 'pear', channel)
      }
      if (this.interactionCoordinator) {
        return this.interactionCoordinator.receiveRemoteResult({
          canonical,
          frame,
          key,
          route,
          channel
        })
      }
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'pear', channel)
    }

    let sequence = null
    if (frame.type === MESSAGE_TYPES.WORLD_EVENT) {
      sequence = frame.payload.sequence
      const last = this.worldState.lastWorldSequence
      if (sequence <= last) return this._duplicate(frame, key, 'pear', channel)
      if (sequence !== last + 1n) {
        return this._reject(frame, ERROR_CODES.SEQUENCE_GAP, 'pear', channel)
      }
    }
    try {
      authorizeRemoteFrame(frame, this._remoteContext(route, channel))
    } catch (error) {
      return this._reject(frame, error.wireCode || ERROR_CODES.INVALID_STATE, 'pear', channel)
    }
    if (
      frame.type !== MESSAGE_TYPES.INTERACTION_REQUEST &&
      frame.type !== MESSAGE_TYPES.WORLD_EVENT
    ) {
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'pear', channel)
    }
    if (frame.type === MESSAGE_TYPES.INTERACTION_REQUEST && this.interactionCoordinator) {
      return this.interactionCoordinator.receiveRemoteRequest({
        canonical,
        frame,
        key,
        route,
        channel
      })
    }

    const ble = this.bleDelivery.reserve()
    if (!ble) return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'pear', channel)
    const pear = this.reservePearSend(channel)
    if (!pear) {
      this.bleDelivery.cancel(ble)
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'pear', channel)
    }
    const ack = this._ack(frame, ACK_STATUSES.RECEIVED, 'pear')
    this._insert(key)
    let primaryTransferred = false
    try {
      this.bleDelivery.commit(ble, canonical, (result) => this._bleResult('frame', key, result))
      primaryTransferred = true
      if (sequence !== null) this.worldState.lastWorldSequence = sequence
      this.commitPearSend(pear, ack, (result) => this._result('pear', 'ack', key, result))
    } catch (error) {
      if (!primaryTransferred) {
        this.duplicates.delete(key)
        safeCancel(this.bleDelivery.cancel.bind(this.bleDelivery), ble)
        safeCancel(this.cancelPearSend, pear)
      } else {
        safeCancel(this.cancelPearSend, pear)
        this._result('pear', 'ack', key, { ok: false, code: error.code || 'COMMIT_FAILED' })
      }
      return primaryTransferred
        ? accepted(key, 'SEND_LOCAL_BLE')
        : rejected(ERROR_CODES.INTERNAL_ERROR)
    }
    this._action(
      'PEAR_TO_BLE',
      key,
      frame,
      channel,
      this.bleDelivery.localOmaId.toString('hex'),
      null
    )
    return accepted(key, 'SEND_LOCAL_BLE')
  }

  receiveReplicatedWorldEvent(canonicalFrame) {
    const canonical = Buffer.from(canonicalFrame)
    const frame = decodeFrame(canonical)
    const key = duplicateKey(frame)
    if (this.duplicates.has(key)) {
      return { status: 'IGNORED_DUPLICATE', key, action: 'NO_ACTION', errorCode: null }
    }
    if (this.closed || frame.type !== MESSAGE_TYPES.WORLD_EVENT) {
      return rejected(ERROR_CODES.INVALID_STATE)
    }
    const sequence = frame.payload.sequence
    if (sequence <= this.worldState.lastWorldSequence) {
      return { status: 'IGNORED_DUPLICATE', key, action: 'NO_ACTION', errorCode: null }
    }
    if (sequence !== this.worldState.lastWorldSequence + 1n) {
      return rejected(ERROR_CODES.SEQUENCE_GAP)
    }
    const ble = this.bleDelivery.reserve()
    if (!ble) return rejected(ERROR_CODES.QUEUE_FULL)
    this._insert(key)
    try {
      this.bleDelivery.commit(ble, canonical, (result) =>
        this._bleResult('replicated-world', key, result)
      )
      this.worldState.lastWorldSequence = sequence
    } catch {
      this.duplicates.delete(key)
      safeCancel(this.bleDelivery.cancel.bind(this.bleDelivery), ble)
      return rejected(ERROR_CODES.INTERNAL_ERROR)
    }
    return accepted(key, 'SEND_LOCAL_BLE')
  }

  addRemoteRoute(route) {
    const stored = this.routes.addRemote(route)
    this.peerListDirty = true
    this._pumpPeerList()
    return stored
  }

  removeRemoteRoute(omaId, channel) {
    const removed = this.routes.removeRemote(omaId, channel)
    if (removed) {
      this.peerListDirty = true
      this._pumpPeerList()
    }
    return removed
  }

  close() {
    this.closed = true
    this.peerListDirty = false
  }

  _remoteContext(route, channel) {
    return {
      remoteOmaId: Buffer.from(route.omaId, 'hex'),
      localOmaId: this.bleDelivery.localOmaId,
      remoteRoute: route,
      channel
    }
  }

  _duplicate(frame, key, transport, channel = null) {
    const reservation =
      transport === 'ble' ? this.bleDelivery.reserve() : this.reservePearSend(channel)
    if (!reservation) return rejected(ERROR_CODES.QUEUE_FULL)
    const ack = this._ack(frame, ACK_STATUSES.IGNORED_DUPLICATE, transport)
    try {
      if (transport === 'ble') {
        this.bleDelivery.commit(reservation, ack, (result) => this._bleResult('ack', key, result))
      } else {
        this.commitPearSend(reservation, ack, (result) => this._result('pear', 'ack', key, result))
      }
    } catch {
      return rejected(ERROR_CODES.INTERNAL_ERROR)
    }
    this._action('DUPLICATE', key, frame, channel, null, null)
    return { status: 'IGNORED_DUPLICATE', key, action: 'NO_ACTION', errorCode: null }
  }

  _reject(frame, code, transport, channel = null) {
    const reservation =
      transport === 'ble' ? this.bleDelivery.reserve() : this.reservePearSend(channel)
    if (reservation) {
      const errorFrame = this._error(frame, code, transport)
      try {
        if (transport === 'ble') {
          this.bleDelivery.commit(reservation, errorFrame, (result) =>
            this._bleResult('error', null, result)
          )
        } else {
          this.commitPearSend(reservation, errorFrame, (result) =>
            this._result('pear', 'error', null, result)
          )
        }
      } catch {}
    }
    this._action('REJECTED', null, frame, channel, null, code)
    return rejected(code)
  }

  _ack(frame, status, transport) {
    return this.createAckFrame({
      messageId: this.messageIds.next(),
      sourceId: GATEWAY_ID,
      destinationId: transport === 'ble' ? this.bleDelivery.localOmaId : GATEWAY_ID,
      relatedFrame: frame,
      status
    })
  }

  _error(frame, errorCode, transport) {
    return this.createErrorFrame({
      messageId: this.messageIds.next(),
      sourceId: GATEWAY_ID,
      destinationId: transport === 'ble' ? this.bleDelivery.localOmaId : GATEWAY_ID,
      relatedFrame: frame,
      errorCode,
      detail: ''
    })
  }

  _insert(key) {
    this.duplicates.set(key, true)
    if (this.duplicates.size > CAPACITIES.OMAWAY_DUPLICATE_CACHE) {
      this.duplicates.delete(this.duplicates.keys().next().value)
    }
  }

  _pumpPeerList() {
    if (this.closed || !this.peerListDirty || this.peerListInFlight) return
    const reservation = this.bleDelivery.reserve()
    if (!reservation) return
    this.peerListDirty = false
    this.peerListInFlight = true
    let frame
    try {
      frame = this.createPeerListFrame({
        messageId: this.messageIds.next(),
        destinationId: this.bleDelivery.localOmaId,
        peers: this.routes
          .listPeers()
          .map((route) => ({ omaId: Buffer.from(route.omaId, 'hex'), presence: PRESENCE.ONLINE }))
      })
      this.bleDelivery.commit(reservation, frame, (result) => {
        this.peerListInFlight = false
        if (!result.ok && !this.closed) this.peerListDirty = true
        this._result('ble', 'peer-list', null, result)
        this._pumpPeerList()
      })
      this._action('PEER_LIST_TO_BLE', null, decodeFrame(frame), null, null, null)
    } catch (error) {
      this.peerListInFlight = false
      this.peerListDirty = true
      safeCancel(this.bleDelivery.cancel.bind(this.bleDelivery), reservation)
      throw error
    }
  }

  _bleResult(purpose, key, result) {
    this._result('ble', purpose, key, result)
    this._pumpPeerList()
  }

  _result(transport, purpose, key, result) {
    try {
      this.onResult({
        transport,
        purpose,
        key,
        ok: result?.ok === true,
        code: result?.code ?? null,
        response: result?.response ?? null
      })
    } catch {}
  }

  _action(type, key, frame, channel, destinationOmaId, errorCode) {
    try {
      this.onAction({ type, key, frameType: frame.type, channel, destinationOmaId, errorCode })
    } catch {}
  }
}

function duplicateKey(frame) {
  return `${frame.sourceId.toString('hex')}:${frame.messageId.toString('hex')}`
}
function accepted(key, action) {
  return { status: 'ACCEPTED', key, action, errorCode: null }
}
function rejected(errorCode) {
  return { status: 'REJECTED', key: null, action: 'NO_ACTION', errorCode }
}
function safeCancel(cancel, token) {
  try {
    cancel(token)
  } catch {}
}

module.exports = { Router }
