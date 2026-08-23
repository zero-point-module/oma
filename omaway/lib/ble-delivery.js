const { decodeFrame } = require('./protocol-codec')
const {
  CAPACITIES,
  FLAGS,
  FRAME,
  MESSAGE_TYPES,
  RETRIES,
  TIMEOUTS_MS
} = require('./protocol-constants')

class BleDeliveryError extends Error {
  constructor(code, message = code) {
    super(message)
    this.name = 'BleDeliveryError'
    this.code = code
  }
}

class BleDelivery {
  constructor({
    localOmaId,
    sendPhysical,
    setTimer = setTimeout,
    clearTimer = clearTimeout,
    ackTimeout = TIMEOUTS_MS.BLE_ACK,
    retries = RETRIES.BLE,
    capacity = CAPACITIES.OMA_OUTBOUND_QUEUE
  }) {
    if (
      !Buffer.isBuffer(localOmaId) ||
      localOmaId.length !== FRAME.OMA_ID_BYTES ||
      localOmaId.every((byte) => byte === 0)
    ) {
      throw new TypeError('localOmaId must be a nonzero 16-byte Buffer')
    }
    if (typeof sendPhysical !== 'function') throw new TypeError('sendPhysical must be a function')
    this.localOmaId = Buffer.from(localOmaId)
    this.sendPhysical = sendPhysical
    this.setTimer = setTimer
    this.clearTimer = clearTimer
    this.ackTimeout = ackTimeout
    this.maxAttempts = retries + 1
    this.capacity = capacity
    this.queue = []
    this.active = null
    this.reservations = new Set()
    this.stopped = false
    this.destroyed = false
    this.generation = 0
  }

  get size() {
    return this.reservations.size + this.queue.length + (this.active ? 1 : 0)
  }

  reserve() {
    if (this.stopped || this.destroyed || this.size >= this.capacity) return null
    const reservation = {}
    this.reservations.add(reservation)
    return reservation
  }

  cancel(reservation) {
    if (!this.reservations.delete(reservation)) {
      throw new BleDeliveryError('INVALID_RESERVATION')
    }
  }

  commit(reservation, frame, onComplete) {
    if (this.destroyed) throw new BleDeliveryError('BLE_SHUTDOWN')
    if (this.stopped) throw new BleDeliveryError('BLE_DISCONNECTED')
    if (!this.reservations.has(reservation)) throw new BleDeliveryError('INVALID_RESERVATION')
    try {
      if (typeof onComplete !== 'function') throw new TypeError('onComplete must be a function')
      const canonical = Buffer.from(frame)
      const decoded = decodeFrame(canonical)
      this.reservations.delete(reservation)
      this.queue.push({
        frame: canonical,
        decoded,
        sourceId: Buffer.from(decoded.sourceId),
        messageId: Buffer.from(decoded.messageId),
        ackRequired: (decoded.flags & FLAGS.ACK_REQUIRED) !== 0,
        attempts: 0,
        responseEligible: false,
        timer: null,
        timerGeneration: 0,
        writeGeneration: 0,
        writePending: false,
        completed: false,
        onComplete,
        state: 'QUEUED'
      })
    } catch (error) {
      this.reservations.delete(reservation)
      throw error
    }
    this._startNext()
  }

  receiveFrame(frame) {
    if (this.destroyed) return false
    let response
    try {
      response = decodeFrame(frame)
    } catch {
      return false
    }
    const active = this.active
    if (!active || active.completed || !active.responseEligible) return false
    if (response.type !== MESSAGE_TYPES.ACK && response.type !== MESSAGE_TYPES.ERROR) return false
    if (
      !response.sourceId.equals(this.localOmaId) ||
      !response.destinationId.equals(active.sourceId)
    ) {
      return false
    }
    const payload = response.payload
    const source =
      response.type === MESSAGE_TYPES.ACK ? payload.acknowledgedSourceId : payload.relatedSourceId
    const message =
      response.type === MESSAGE_TYPES.ACK ? payload.acknowledgedMessageId : payload.relatedMessageId
    if (!source.equals(active.sourceId) || !message.equals(active.messageId)) return false

    this._clearAckTimer(active)
    if (response.type === MESSAGE_TYPES.ACK) this._complete(active, true, null, null, response)
    else this._complete(active, false, 'REMOTE_ERROR', null, response)
    return true
  }

  disconnect(error = null) {
    if (this.destroyed || this.stopped) return
    this.stopped = true
    this._cancelAll('BLE_DISCONNECTED', error)
  }

  destroy(error = null) {
    if (this.destroyed) return
    this.destroyed = true
    this.stopped = true
    this._cancelAll('BLE_SHUTDOWN', error)
    this.active = null
  }

  _startNext() {
    if (this.active || this.stopped || this.destroyed || this.queue.length === 0) return
    this.active = this.queue.shift()
    this._sendAttempt(this.active)
  }

  _sendAttempt(active) {
    if (this.active !== active || active.completed || this.stopped) return
    active.attempts++
    active.state = active.attempts === 1 ? 'WAIT_WRITE' : 'WAIT_WRITE_RETRY'
    active.writePending = true
    const generation = ++this.generation
    active.writeGeneration = generation
    let physical
    try {
      physical = this.sendPhysical(active.frame)
    } catch (error) {
      active.writePending = false
      this._complete(active, false, 'SEND_FAILED', error, null)
      return
    }
    Promise.resolve(physical).then(
      (result) => this._receiveWrite(active, generation, result),
      (error) => this._receiveWrite(active, generation, { rejected: true, error })
    )
  }

  _receiveWrite(active, generation, result) {
    if (this.destroyed || this.active !== active || active.writeGeneration !== generation) return
    if (!active.writePending) return
    active.writePending = false
    if (active.completed) {
      this._release(active)
      return
    }
    if (result?.rejected) {
      this._complete(active, false, 'SEND_FAILED', result.error, null)
      return
    }
    if (!result || result.ok !== true) {
      this._complete(active, false, 'HOST_WRITE_FAILED', result?.error ?? null, null)
      return
    }
    if (!active.ackRequired) {
      this._complete(active, true, null, null, null)
      return
    }
    active.responseEligible = true
    active.state = 'WAIT_ACK'
    const timerGeneration = ++active.timerGeneration
    active.timer = this.setTimer(() => this._onTimeout(active, timerGeneration), this.ackTimeout)
  }

  _onTimeout(active, generation) {
    if (
      this.destroyed ||
      this.stopped ||
      this.active !== active ||
      active.completed ||
      active.state !== 'WAIT_ACK' ||
      active.timerGeneration !== generation
    ) {
      return
    }
    this._clearAckTimer(active)
    if (active.attempts < this.maxAttempts) this._sendAttempt(active)
    else this._complete(active, false, 'ACK_TIMEOUT', null, null)
  }

  _clearAckTimer(active) {
    active.timerGeneration++
    if (active.timer !== null) {
      this.clearTimer(active.timer)
      active.timer = null
    }
  }

  _complete(active, ok, code, error, response) {
    if (active.completed) return
    active.completed = true
    this._clearAckTimer(active)
    const result = ok
      ? { ok: true, frame: active.frame, response }
      : {
          ok: false,
          frame: active.frame,
          code,
          error: error || new BleDeliveryError(code),
          response
        }
    try {
      active.onComplete(result)
    } catch {}
    if (active.writePending) active.state = 'DRAIN_WRITE'
    else this._release(active)
  }

  _release(active) {
    if (this.active !== active) return
    this.active = null
    this._startNext()
  }

  _cancelAll(code, error) {
    this.reservations.clear()
    const active = this.active
    if (active) {
      this._clearAckTimer(active)
      if (!active.completed) this._complete(active, false, code, error, null)
      if (!active.writePending) this.active = null
    }
    const queued = this.queue.splice(0)
    for (const item of queued) this._completeDetached(item, code, error)
  }

  _completeDetached(item, code, error) {
    if (item.completed) return
    item.completed = true
    try {
      item.onComplete({
        ok: false,
        frame: item.frame,
        code,
        error: error || new BleDeliveryError(code),
        response: null
      })
    } catch {}
  }
}

module.exports = { BleDelivery, BleDeliveryError }
