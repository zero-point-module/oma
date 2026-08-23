const { decodeFrame } = require('./protocol-codec')
const {
  ACK_STATUSES,
  CAPACITIES,
  DECISIONS,
  ERROR_CODES,
  FRAME,
  INTERACTIONS,
  RESULTS,
  TIMEOUTS_MS
} = require('./protocol-constants')

const GATEWAY_ID = Buffer.alloc(FRAME.OMA_ID_BYTES)
const SOURCE_RESULT_WATCHDOG_MS = 30000

class InteractionCoordinator {
  constructor(options = {}) {
    if (
      !Buffer.isBuffer(options.localOmaId) ||
      options.localOmaId.length !== 16 ||
      options.localOmaId.every((b) => b === 0)
    ) {
      throw new TypeError('localOmaId must be a nonzero 16-byte Buffer')
    }
    for (const name of ['duplicates', 'messageIds', 'bleDelivery']) {
      if (!options[name]) throw new TypeError(`${name} is required`)
    }
    for (const name of [
      'reservePearSend',
      'cancelPearSend',
      'commitPearSend',
      'createAckFrame',
      'createErrorFrame',
      'createInteractionResultFrame'
    ]) {
      if (typeof options[name] !== 'function') throw new TypeError(`${name} is required`)
    }
    if (
      typeof options.messageIds.next !== 'function' ||
      typeof options.bleDelivery.reserve !== 'function' ||
      typeof options.bleDelivery.commit !== 'function' ||
      typeof options.bleDelivery.cancel !== 'function'
    ) {
      throw new TypeError('delivery dependency is invalid')
    }
    this.localOmaId = Buffer.from(options.localOmaId)
    this.publisher = options.publisher === true
    this.duplicates = options.duplicates
    this.messageIds = options.messageIds
    this.bleDelivery = options.bleDelivery
    this.reservePearSend = options.reservePearSend
    this.cancelPearSend = options.cancelPearSend
    this.commitPearSend = options.commitPearSend
    this.createAckFrame = options.createAckFrame
    this.createErrorFrame = options.createErrorFrame
    this.createInteractionResultFrame = options.createInteractionResultFrame
    this.appendAcceptedResult = options.appendAcceptedResult || (() => Promise.resolve())
    this.setTimer = options.setTimer || setTimeout
    this.clearTimer = options.clearTimer || clearTimeout
    this.decisionTimeout = options.decisionTimeout ?? TIMEOUTS_MS.INTERACTION_DECISION
    this.resultWatchdog = options.resultWatchdog ?? SOURCE_RESULT_WATCHDOG_MS
    this.onStatus = options.onStatus || (() => {})
    this.onAuditError = options.onAuditError || (() => {})
    this.records = new Map()
    this.closed = false
    this.disconnecting = false
    this.waiters = []
  }

  getPendingCount() {
    return this.records.size
  }
  receiveLocalRequest(input) {
    const { canonical, frame, key, route } = input
    if (this.duplicates.has(key)) return this._duplicate(frame, key, 'ble')
    if (
      this.closed ||
      frame.payload.interactionType !== INTERACTIONS.GREET ||
      !frame.sourceId.equals(this.localOmaId) ||
      !route ||
      route.channel === null ||
      route.omaId !== frame.destinationId.toString('hex')
    ) {
      return this._reject(frame, ERROR_CODES.DESTINATION_UNAVAILABLE, 'ble')
    }
    if (this.records.size >= CAPACITIES.OMAWAY_PENDING_INTERACTIONS) {
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    }
    const pear = this.reservePearSend(route.channel)
    if (!pear) return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    const ble = this.bleDelivery.reserve()
    if (!ble) {
      this._cancelPear(pear)
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    }
    const ack = this._ack(frame, ACK_STATUSES.RECEIVED, 'ble')
    const record = this._record('source', frame, key, canonical, route.channel)
    record.state = 'WAITING_FOR_ROUTE_ACK'
    this.records.set(record.interactionKey, record)
    try {
      this.onStatus(this.records.size)
    } catch {}
    this._commitKey(key)
    try {
      this.commitPearSend(pear, canonical, (result) => this._sourceRequestComplete(record, result))
      record.deliveries.requestPear.transferred = true
      this.bleDelivery.commit(ble, ack, () => this._notifyBleCapacity())
      record.deliveries.requestBle.transferred = true
    } catch (error) {
      if (!record.deliveries.requestPear.transferred) {
        this.duplicates.delete(key)
        this.records.delete(record.interactionKey)
        this._cancelPear(pear)
        this._cancelBle(ble)
        return rejected(ERROR_CODES.INTERNAL_ERROR)
      }
      this._cancelBle(ble)
    }
    return accepted(key, 'SOURCE_REQUEST', true)
  }

  receiveRemoteRequest({ canonical, frame, key, route, channel }) {
    if (this.duplicates.has(key)) return this._duplicate(frame, key, 'pear', channel)
    if (
      this.closed ||
      frame.payload.interactionType !== INTERACTIONS.GREET ||
      !route ||
      route.channel !== channel ||
      route.omaId !== frame.sourceId.toString('hex') ||
      !frame.destinationId.equals(this.localOmaId)
    ) {
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'pear', channel)
    }
    if (this.records.size >= CAPACITIES.OMAWAY_PENDING_INTERACTIONS) {
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'pear', channel)
    }
    const ble = this.bleDelivery.reserve()
    if (!ble) return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'pear', channel)
    const pear = this.reservePearSend(channel)
    if (!pear) {
      this._cancelBle(ble)
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'pear', channel)
    }
    const ack = this._ack(frame, ACK_STATUSES.RECEIVED, 'pear')
    const record = this._record('destination', frame, key, canonical, channel)
    record.state = 'DELIVERING_REQUEST_LOCAL'
    this.records.set(record.interactionKey, record)
    try {
      this.onStatus(this.records.size)
    } catch {}
    this._commitKey(key)
    try {
      this.bleDelivery.commit(ble, canonical, (result) =>
        this._destinationRequestComplete(record, result)
      )
      record.deliveries.requestBle.transferred = true
      this.commitPearSend(pear, ack, () => this._notifyPearCapacity(channel))
      record.deliveries.requestPear.transferred = true
    } catch {
      if (!record.deliveries.requestBle.transferred) {
        this.duplicates.delete(key)
        this.records.delete(record.interactionKey)
        this._cancelBle(ble)
        this._cancelPear(pear)
        return rejected(ERROR_CODES.INTERNAL_ERROR)
      }
      this._cancelPear(pear)
    }
    return accepted(key, 'DESTINATION_REQUEST', true)
  }

  receiveLocalDecision({ frame, key }) {
    if (this.duplicates.has(key)) return this._duplicate(frame, key, 'ble')
    const record = this.records.get(
      interactionKey(frame.payload.requestSourceId, frame.payload.requestMessageId)
    )
    if (
      this.closed ||
      !record ||
      record.role !== 'destination' ||
      record.state !== 'WAITING_FOR_DECISION' ||
      !frame.sourceId.equals(this.localOmaId) ||
      !frame.destinationId.equals(GATEWAY_ID)
    ) {
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'ble')
    }
    const result =
      frame.payload.decision === DECISIONS.ACCEPT
        ? RESULTS.ACCEPTED
        : frame.payload.decision === DECISIONS.REJECT
          ? RESULTS.REJECTED
          : null
    if (result === null) return this._reject(frame, ERROR_CODES.INVALID_STATE, 'ble')
    const ackReservation = this.bleDelivery.reserve()
    if (!ackReservation) return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    const local = this.bleDelivery.reserve()
    if (!local) {
      this._cancelBle(ackReservation)
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    }
    const remote = record.routeUsable ? this.reservePearSend(record.sourceRouteOwner) : null
    if (!remote) {
      this._cancelBle(ackReservation)
      this._cancelBle(local)
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'ble')
    }
    let frames
    try {
      frames = this._resultFrames(record, result)
    } catch {
      this._cancelBle(ackReservation)
      this._cancelBle(local)
      this._cancelPear(remote)
      return this._reject(frame, ERROR_CODES.INTERNAL_ERROR, 'ble')
    }
    if (
      !this._transition(record, 'WAITING_FOR_DECISION', 'DELIVERING_RESULTS', () => {
        this._clearRecordTimer(record)
        this._storeResults(record, result, frames)
      })
    ) {
      this._cancelBle(ackReservation)
      this._cancelBle(local)
      this._cancelPear(remote)
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'ble')
    }
    this._commitKey(key)
    try {
      this.bleDelivery.commit(ackReservation, this._ack(frame, ACK_STATUSES.RECEIVED, 'ble'), () =>
        this._notifyBleCapacity()
      )
    } catch {
      this._cancelBle(ackReservation)
    }
    this._commitDestinationResults(record, local, remote)
    return accepted(key, 'DESTINATION_DECISION', true)
  }

  receiveRemoteResult({ canonical, frame, key, route, channel }) {
    if (this.duplicates.has(key)) return this._duplicate(frame, key, 'pear', channel)
    const record = this.records.get(
      interactionKey(frame.payload.requestSourceId, frame.payload.requestMessageId)
    )
    if (
      this.closed ||
      !record ||
      record.role !== 'source' ||
      record.state !== 'WAITING_FOR_RESULT' ||
      record.sourceRouteOwner !== channel ||
      route?.channel !== channel ||
      !frame.sourceId.equals(record.destinationOmaId) ||
      !frame.destinationId.equals(this.localOmaId)
    ) {
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'pear', channel)
    }
    const ble = this.bleDelivery.reserve()
    if (!ble) return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'pear', channel)
    const pear = this.reservePearSend(channel)
    if (!pear) {
      this._cancelBle(ble)
      return this._reject(frame, ERROR_CODES.QUEUE_FULL, 'pear', channel)
    }
    if (
      !this._transition(record, 'WAITING_FOR_RESULT', 'DELIVERING_RESULT_LOCAL', () => {
        this._clearRecordTimer(record)
        record.terminalSelected = true
        record.terminalResult = frame.payload.result
      })
    ) {
      this._cancelBle(ble)
      this._cancelPear(pear)
      return this._reject(frame, ERROR_CODES.INVALID_STATE, 'pear', channel)
    }
    this._commitKey(key)
    try {
      this.commitPearSend(pear, this._ack(frame, ACK_STATUSES.RECEIVED, 'pear'), () =>
        this._notifyPearCapacity(channel)
      )
    } catch {
      this._cancelPear(pear)
    }
    try {
      this.bleDelivery.commit(ble, canonical, () => {
        if (this._transition(record, 'DELIVERING_RESULT_LOCAL', 'COMPLETE')) this._remove(record)
        this._notifyBleCapacity()
      })
    } catch {
      this._cancelBle(ble)
      if (this._transition(record, 'DELIVERING_RESULT_LOCAL', 'COMPLETE')) this._remove(record)
    }
    this._append(record, canonical, frame.payload.result)
    return accepted(key, 'SOURCE_RESULT', true)
  }

  onRouteClosed(channel) {
    for (const record of [...this.records.values()]) {
      if (record.sourceRouteOwner !== channel) continue
      record.routeUsable = false
      if (
        record.role === 'source' &&
        (record.state === 'WAITING_FOR_ROUTE_ACK' || record.state === 'WAITING_FOR_RESULT')
      ) {
        this._sourceFailure(
          record,
          record.state,
          ERROR_CODES.DESTINATION_UNAVAILABLE,
          'CHANNEL_CLOSED'
        )
      } else if (
        record.role === 'destination' &&
        record.state === 'DELIVERING_RESULTS' &&
        !record.terminalLegs.remote
      ) {
        record.pendingIntents.destinationResultPear = false
        record.terminalLegs.remote = 'UNUSABLE_CHANNEL'
        this._maybeComplete(record)
      }
    }
  }
  onBleCapacity() {
    for (const r of [...this.records.values()]) {
      if (r.pendingIntents.sourceErrorBle && !this._pumpSourceError(r)) break
      if (r.pendingIntents.destinationResultBle && !this._pumpDestinationLocal(r)) break
    }
  }
  onPearCapacity(channel) {
    for (const r of [...this.records.values()]) {
      if (
        r.sourceRouteOwner === channel &&
        r.pendingIntents.destinationResultPear &&
        !this._pumpDestinationRemote(r)
      ) {
        break
      }
    }
  }
  _notifyBleCapacity() {
    try {
      this.onBleCapacity()
    } catch {}
  }
  _notifyPearCapacity(channel) {
    try {
      this.onPearCapacity(channel)
    } catch {}
  }

  disconnectBle() {
    if (this.disconnecting) return this._waitEmpty()
    this.disconnecting = true
    this.closed = true
    for (const r of [...this.records.values()]) {
      this._clearRecordTimer(r)
      if (r.role === 'source') this._remove(r)
      else if (r.state === 'DELIVERING_REQUEST_LOCAL' || r.state === 'WAITING_FOR_DECISION') {
        const old = r.state
        if (
          this._transition(r, old, 'DELIVERING_RESULTS', () => {
            this._storeResults(r, RESULTS.UNAVAILABLE, this._resultFrames(r, RESULTS.UNAVAILABLE))
            r.terminalLegs.local = 'BLE_DISCONNECTED'
          })
        ) {
          if (r.routeUsable) {
            r.pendingIntents.destinationResultPear = true
            this._pumpDestinationRemote(r)
          } else {
            r.terminalLegs.remote = 'UNUSABLE_CHANNEL'
            this._maybeComplete(r)
          }
        }
      } else if (r.state === 'DELIVERING_RESULTS') {
        if (!r.terminalLegs.local) r.terminalLegs.local = 'BLE_DISCONNECTED'
        this._maybeComplete(r)
      } else this._remove(r)
    }
    return this._waitEmpty()
  }
  shutdown() {
    if (this.closed && !this.disconnecting && this.records.size === 0) return
    this.closed = true
    for (const r of [...this.records.values()]) {
      this._clearRecordTimer(r)
      this._remove(r)
    }
  }

  _record(role, frame, requestKey, canonical, channel) {
    return {
      interactionKey: interactionKey(frame.sourceId, frame.messageId),
      role,
      state: null,
      requestKey,
      requestFrame: Buffer.from(canonical),
      requestSourceId: Buffer.from(frame.sourceId),
      requestMessageId: Buffer.from(frame.messageId),
      sourceOmaId: Buffer.from(frame.sourceId),
      destinationOmaId: Buffer.from(frame.destinationId),
      sourceRouteOwner: channel,
      routeUsable: true,
      timer: null,
      timerGeneration: 0,
      terminalSelected: false,
      terminalResult: null,
      terminalCause: null,
      resultToSourceFrame: null,
      resultToDestinationFrame: null,
      retainedSourceError: null,
      deliveries: { requestPear: {}, requestBle: {} },
      pendingIntents: {
        sourceErrorBle: false,
        destinationResultBle: false,
        destinationResultPear: false
      },
      terminalLegs: { local: null, remote: null },
      appendStarted: false,
      complete: false,
      removed: false
    }
  }
  _transition(r, expected, next, mutate = () => {}) {
    if (r.removed || this.records.get(r.interactionKey) !== r || r.state !== expected) return false
    mutate()
    r.state = next
    return true
  }
  _sourceRequestComplete(r, result) {
    this._notifyPearCapacity(r.sourceRouteOwner)
    if (result?.ok) {
      if (this._transition(r, 'WAITING_FOR_ROUTE_ACK', 'WAITING_FOR_RESULT')) {
        this._startTimer(r, this.resultWatchdog, () =>
          this._sourceFailure(r, 'WAITING_FOR_RESULT', ERROR_CODES.INTERACTION_TIMEOUT, 'WATCHDOG')
        )
      }
    } else {
      this._sourceFailure(
        r,
        'WAITING_FOR_ROUTE_ACK',
        typeof result?.code === 'number' ? result.code : ERROR_CODES.DESTINATION_UNAVAILABLE,
        result?.code || 'ACK_TIMEOUT'
      )
    }
  }
  _sourceFailure(r, expected, code, cause) {
    if (
      !this._transition(r, expected, 'DELIVERING_SOURCE_ERROR', () => {
        this._clearRecordTimer(r)
        r.terminalSelected = true
        r.terminalCause = cause
        r.retainedSourceError = this._error(r.requestFrame, code, 'ble')
        r.pendingIntents.sourceErrorBle = true
      })
    ) {
      return false
    }
    this._pumpSourceError(r)
    return true
  }
  _pumpSourceError(r) {
    if (!r.pendingIntents.sourceErrorBle) return true
    const token = this.bleDelivery.reserve()
    if (!token) return false
    r.pendingIntents.sourceErrorBle = false
    try {
      this.bleDelivery.commit(token, r.retainedSourceError, () => {
        if (this._transition(r, 'DELIVERING_SOURCE_ERROR', 'COMPLETE')) this._remove(r)
        this._notifyBleCapacity()
      })
    } catch {
      this._cancelBle(token)
      this._remove(r)
    }
    return true
  }
  _destinationRequestComplete(r, result) {
    this._notifyBleCapacity()
    if (result?.ok) {
      if (this._transition(r, 'DELIVERING_REQUEST_LOCAL', 'WAITING_FOR_DECISION')) {
        this._startTimer(r, this.decisionTimeout, () =>
          this._destinationTerminal(r, 'WAITING_FOR_DECISION', RESULTS.TIMEOUT, 'TIMEOUT')
        )
      }
    } else {
      this._destinationTerminal(
        r,
        'DELIVERING_REQUEST_LOCAL',
        result?.code === 'BLE_DISCONNECTED' ? RESULTS.UNAVAILABLE : RESULTS.FAILED,
        result?.code || 'FAILED'
      )
    }
  }
  _destinationTerminal(r, expected, result, cause) {
    let frames
    try {
      frames = this._resultFrames(r, result)
    } catch {
      return false
    }
    if (
      !this._transition(r, expected, 'DELIVERING_RESULTS', () => {
        this._clearRecordTimer(r)
        this._storeResults(r, result, frames)
        r.terminalCause = cause
      })
    ) {
      return false
    }
    r.pendingIntents.destinationResultBle = true
    r.pendingIntents.destinationResultPear = r.routeUsable
    if (!r.routeUsable) r.terminalLegs.remote = 'UNUSABLE_CHANNEL'
    this._append(r, r.resultToDestinationFrame, result)
    this._pumpDestinationLocal(r)
    this._pumpDestinationRemote(r)
    this._maybeComplete(r)
    return true
  }
  _resultFrames(r, result) {
    return {
      source: this.createInteractionResultFrame({
        messageId: this.messageIds.next(),
        sourceId: r.destinationOmaId,
        destinationId: r.sourceOmaId,
        requestSourceId: r.requestSourceId,
        requestMessageId: r.requestMessageId,
        result
      }),
      destination: this.createInteractionResultFrame({
        messageId: this.messageIds.next(),
        sourceId: r.destinationOmaId,
        destinationId: r.destinationOmaId,
        requestSourceId: r.requestSourceId,
        requestMessageId: r.requestMessageId,
        result
      })
    }
  }
  _storeResults(r, result, f) {
    r.terminalSelected = true
    r.terminalResult = result
    r.resultToSourceFrame = f.source
    r.resultToDestinationFrame = f.destination
  }
  _commitDestinationResults(r, local, remote) {
    try {
      this.bleDelivery.commit(local, r.resultToDestinationFrame, (x) => {
        r.terminalLegs.local = evidence(x, 'BLE')
        this._maybeComplete(r)
        this._notifyBleCapacity()
      })
    } catch {
      this._cancelBle(local)
      r.terminalLegs.local = 'SEND_FAILED'
    }
    try {
      this.commitPearSend(remote, r.resultToSourceFrame, (x) => {
        r.terminalLegs.remote = evidence(x, 'PEAR')
        this._maybeComplete(r)
        this._notifyPearCapacity(r.sourceRouteOwner)
      })
    } catch {
      this._cancelPear(remote)
      r.terminalLegs.remote = r.routeUsable ? 'SEND_FAILED' : 'UNUSABLE_CHANNEL'
    }
    this._append(r, r.resultToDestinationFrame, r.terminalResult)
    this._maybeComplete(r)
  }
  _pumpDestinationLocal(r) {
    if (!r.pendingIntents.destinationResultBle) return true
    const x = this.bleDelivery.reserve()
    if (!x) return false
    r.pendingIntents.destinationResultBle = false
    this.bleDelivery.commit(x, r.resultToDestinationFrame, (v) => {
      r.terminalLegs.local = evidence(v, 'BLE')
      this._maybeComplete(r)
      this._notifyBleCapacity()
    })
    return true
  }
  _pumpDestinationRemote(r) {
    if (!r.pendingIntents.destinationResultPear) return true
    if (!r.routeUsable) {
      r.pendingIntents.destinationResultPear = false
      r.terminalLegs.remote = 'UNUSABLE_CHANNEL'
      this._maybeComplete(r)
      return true
    }
    const x = this.reservePearSend(r.sourceRouteOwner)
    if (!x) return false
    r.pendingIntents.destinationResultPear = false
    this.commitPearSend(x, r.resultToSourceFrame, (v) => {
      r.terminalLegs.remote = evidence(v, 'PEAR')
      this._maybeComplete(r)
      this._notifyPearCapacity(r.sourceRouteOwner)
    })
    return true
  }
  _maybeComplete(r) {
    if (
      r.terminalLegs.local &&
      r.terminalLegs.remote &&
      this._transition(r, 'DELIVERING_RESULTS', 'COMPLETE')
    ) {
      this._remove(r)
    }
  }
  _append(r, bytes, result) {
    if (
      !this.publisher ||
      result !== RESULTS.ACCEPTED ||
      r.appendStarted ||
      !decodeFrame(bytes).destinationId.equals(this.localOmaId)
    ) {
      return
    }
    r.appendStarted = true
    Promise.resolve()
      .then(() => this.appendAcceptedResult(Buffer.from(bytes)))
      .then(
        () => {
          r.appendSettled = true
        },
        (e) => {
          r.appendSettled = true
          try {
            this.onAuditError(e)
          } catch {}
        }
      )
  }
  _startTimer(r, delay, fn) {
    const g = ++r.timerGeneration
    r.timer = this.setTimer(() => {
      if (!r.removed && r.timerGeneration === g) fn()
    }, delay)
  }
  _clearRecordTimer(r) {
    r.timerGeneration++
    if (r.timer !== null) {
      this.clearTimer(r.timer)
      r.timer = null
    }
  }
  _ack(frame, status, transport) {
    return this.createAckFrame({
      messageId: this.messageIds.next(),
      sourceId: GATEWAY_ID,
      destinationId: transport === 'ble' ? this.localOmaId : GATEWAY_ID,
      relatedFrame: frame,
      status
    })
  }
  _error(frameOrBytes, code, transport) {
    const frame = Buffer.isBuffer(frameOrBytes) ? decodeFrame(frameOrBytes) : frameOrBytes
    return this.createErrorFrame({
      messageId: this.messageIds.next(),
      sourceId: GATEWAY_ID,
      destinationId: transport === 'ble' ? this.localOmaId : GATEWAY_ID,
      relatedFrame: frame,
      errorCode: code,
      detail: ''
    })
  }
  _duplicate(frame, key, transport, channel = null) {
    const token = transport === 'ble' ? this.bleDelivery.reserve() : this.reservePearSend(channel)
    if (!token) return rejected(ERROR_CODES.QUEUE_FULL)
    try {
      const bytes = this._ack(frame, ACK_STATUSES.IGNORED_DUPLICATE, transport)
      if (transport === 'ble') {
        this.bleDelivery.commit(token, bytes, () => this._notifyBleCapacity())
      } else {
        this.commitPearSend(token, bytes, () => this._notifyPearCapacity(channel))
      }
    } catch {
      if (transport === 'ble') this._cancelBle(token)
      else this._cancelPear(token)
      return rejected(ERROR_CODES.INTERNAL_ERROR)
    }
    return {
      status: 'IGNORED_DUPLICATE',
      key,
      action: 'NO_ACTION',
      errorCode: null,
      committed: false
    }
  }
  _reject(frame, code, transport, channel = null) {
    const token = transport === 'ble' ? this.bleDelivery.reserve() : this.reservePearSend(channel)
    if (token) {
      try {
        const bytes = this._error(frame, code, transport)
        if (transport === 'ble') {
          this.bleDelivery.commit(token, bytes, () => this._notifyBleCapacity())
        } else {
          this.commitPearSend(token, bytes, () => this._notifyPearCapacity(channel))
        }
      } catch {}
    }
    return rejected(code)
  }
  _commitKey(key) {
    this.duplicates.set(key, true)
    if (this.duplicates.size > CAPACITIES.OMAWAY_DUPLICATE_CACHE) {
      this.duplicates.delete(this.duplicates.keys().next().value)
    }
  }
  _remove(r) {
    if (r.removed) return
    this._clearRecordTimer(r)
    r.removed = true
    r.complete = true
    this.records.delete(r.interactionKey)
    try {
      this.onStatus(this.records.size)
    } catch {}
    if (!this.records.size) for (const resolve of this.waiters.splice(0)) resolve()
  }
  _waitEmpty() {
    return this.records.size
      ? new Promise((resolve) => this.waiters.push(resolve))
      : Promise.resolve()
  }
  _cancelBle(x) {
    try {
      this.bleDelivery.cancel(x)
    } catch {}
  }
  _cancelPear(x) {
    try {
      this.cancelPearSend(x)
    } catch {}
  }
}
function interactionKey(source, message) {
  return `${source.toString('hex')}:${message.toString('hex')}`
}
function accepted(key, action, committed) {
  return { status: 'ACCEPTED', key, action, errorCode: null, committed }
}
function rejected(errorCode) {
  return { status: 'REJECTED', key: null, action: 'NO_ACTION', errorCode, committed: false }
}
function evidence(result, transport) {
  if (result?.ok) return 'DELIVERED'
  if (result?.code === 'CHANNEL_CLOSED') return 'CHANNEL_CLOSED'
  if (result?.code === 'ACK_TIMEOUT') return 'ACK_TIMEOUT'
  if (result?.code === 'BLE_DISCONNECTED') return 'BLE_DISCONNECTED'
  if (result?.code === 'BLE_SHUTDOWN') return 'BLE_SHUTDOWN'
  if (result?.code === 'REMOTE_ERROR' || typeof result?.code === 'number') return 'REMOTE_ERROR'
  return transport === 'BLE' ? 'SEND_FAILED' : 'SEND_FAILED'
}
module.exports = { InteractionCoordinator, SOURCE_RESULT_WATCHDOG_MS }
