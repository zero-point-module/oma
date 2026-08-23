const { BLE, PROTOCOL_VERSION, STATUS, TIMEOUTS_MS } = require('./protocol-constants')
const { FragmentReassembler, fragmentFrame } = require('./ble-codec')

class BleLink {
  constructor({
    createCentral = createAppleCentral,
    createReassembler = createFragmentReassembler,
    setWriteTimer = setTimeout,
    clearWriteTimer = clearTimeout,
    setReconnectTimer = setTimeout,
    clearReconnectTimer = clearTimeout,
    expectedOmaId = null,
    onState = noop,
    onEvent = noop,
    onError = noop
  } = {}) {
    this.createCentral = createCentral
    this.onState = onState
    this.onEvent = onEvent
    this.onError = onError
    this.reassembler = createReassembler({ onError: (error) => this._fail(error) })
    this.setWriteTimer = setWriteTimer
    this.clearWriteTimer = clearWriteTimer
    this.setReconnectTimer = setReconnectTimer
    this.clearReconnectTimer = clearReconnectTimer
    this.expectedOmaId = expectedOmaId
    this.reconnectTimer = null
    this.reconnectAttempt = 0
    this.generation = 0

    this.central = null
    this.peripheral = null
    this.selected = null
    this.service = null
    this.commandCharacteristic = null
    this.eventCharacteristic = null
    this.statusCharacteristic = null
    this.status = null
    this.omaId = null
    this.state = 'idle'
    this.scanning = false
    this.notifying = false
    this.destroyed = false
    this.failed = false
    this.nextTransferId = 1
    this.outbound = null
    this.writeTimer = null
    this.writeGeneration = 0
  }

  start() {
    if (this.central || this.destroyed) return

    let central
    try {
      central = this.createCentral()
    } catch (error) {
      this._fail(error)
      return
    }
    this.central = central
    central.on('stateChange', (state) => this._onStateChange(state))
    central.on('discover', (peripheral) => this._onDiscover(peripheral))
    central.on('connect', (peripheral) => this._onConnect(peripheral))
    central.on('disconnect', (peripheral) => this._onDisconnect(peripheral))
    central.on('error', (error) => this._fail(error))

    this._onStateChange(central.state)
  }

  destroy() {
    if (this.destroyed) return
    this.destroyed = true
    this.generation++
    this._clearReconnectTimer()
    this._cancelOutbound(new Error('oma BLE link destroyed'))
    const releaseError = this._releaseResources()
    this._setState('destroyed')
    if (releaseError) this.onError(releaseError)
  }

  sendFrame(frame) {
    if (this.state !== 'connected' || !this.peripheral || !this.commandCharacteristic) {
      return Promise.reject(new Error('oma BLE link is not connected'))
    }
    if (this.outbound) throw new Error('oma BLE transfer is active')

    const fragments = fragmentFrame(frame, this.nextTransferId)
    return new Promise((resolve, reject) => {
      this.outbound = { fragments, index: 0, resolve, reject }
      this._writeNextFragment()
    })
  }

  _onStateChange(state) {
    if (this.destroyed || this.failed) return

    if (state === 'poweredOn') {
      this._startScan()
      return
    }

    this.generation++
    this._clearReconnectTimer()
    this._cancelOutbound(new Error(`bluetooth state changed to ${state}`))
    if (this.peripheral && this.central) {
      this._callNative(() => this.central.disconnect(this.peripheral))
    }
    this._clearGatt()

    if (this.scanning && !this._callNative(() => this.central.stopScan())) return
    this.scanning = false
    this._setState('waiting-for-bluetooth', { bluetoothState: state })
  }

  _startScan() {
    if (this.scanning || this.selected || this.destroyed || this.failed) return

    this.scanning = true
    if (
      !this._callNative(() =>
        this.central.startScan([BLE.SERVICE_UUID], { allowDuplicates: false })
      )
    ) {
      return
    }
    this._setState('scanning')
  }

  _onDiscover(peripheral) {
    if (!this.scanning || this.selected || this.destroyed || this.failed) return

    if (!this._callNative(() => this.central.stopScan())) return
    this.scanning = false
    this.selected = peripheral
    this._setState('connecting', { peripheralId: peripheral.id })
    this._callNative(() => this.central.connect(peripheral))
  }

  _onConnect(peripheral) {
    if (this.destroyed || this.failed || peripheral.id !== this.selected?.id) return

    this.peripheral = peripheral
    peripheral.on('servicesDiscover', (services) => this._onServicesDiscover(peripheral, services))
    peripheral.on('characteristicsDiscover', (service, characteristics) =>
      this._onCharacteristicsDiscover(peripheral, service, characteristics)
    )
    peripheral.on('read', (characteristic, data) => this._onRead(peripheral, characteristic, data))
    peripheral.on('write', (characteristic) => this._onWrite(peripheral, characteristic))
    peripheral.on('notifyState', (characteristic, notifying) =>
      this._onNotifyState(peripheral, characteristic, notifying)
    )
    peripheral.on('notify', (characteristic, data) =>
      this._onNotify(peripheral, characteristic, data)
    )
    peripheral.on('error', (error) => {
      if (this._isActivePeripheral(peripheral)) this._fail(error)
    })

    this._setState('discovering-services', { peripheralId: peripheral.id })
    this._callNative(() => peripheral.discoverServices([BLE.SERVICE_UUID]))
  }

  _onServicesDiscover(peripheral, services) {
    if (!this._isActivePeripheral(peripheral)) return

    const service = services.find((candidate) => sameUuid(candidate.uuid, BLE.SERVICE_UUID))
    if (!service) {
      this._fail(new Error('oma service not found'))
      return
    }

    this.service = service
    this._setState('discovering-characteristics')
    this._callNative(() =>
      this.peripheral.discoverCharacteristics(service, [
        BLE.COMMAND_UUID,
        BLE.EVENT_UUID,
        BLE.STATUS_UUID
      ])
    )
  }

  _onCharacteristicsDiscover(peripheral, service, characteristics) {
    if (!this._isActivePeripheral(peripheral) || !sameUuid(service?.uuid, BLE.SERVICE_UUID)) {
      return
    }

    this.commandCharacteristic = findCharacteristic(characteristics, BLE.COMMAND_UUID)
    this.eventCharacteristic = findCharacteristic(characteristics, BLE.EVENT_UUID)
    this.statusCharacteristic = findCharacteristic(characteristics, BLE.STATUS_UUID)

    if (!this.commandCharacteristic || !this.eventCharacteristic || !this.statusCharacteristic) {
      this._fail(new Error('required oma characteristic not found'))
      return
    }

    if (!this._callNative(() => this.peripheral.read(this.statusCharacteristic))) return
    this._callNative(() => this.peripheral.subscribe(this.eventCharacteristic))
  }

  _onRead(peripheral, characteristic, data) {
    if (!this._isActivePeripheral(peripheral) || !sameUuid(characteristic?.uuid, BLE.STATUS_UUID)) {
      return
    }

    try {
      const parsed = parseStatus(data)
      if (this.expectedOmaId !== null && parsed.omaId !== this.expectedOmaId) {
        this._rejectCandidate(parsed.omaId)
        return
      }
      if (this.expectedOmaId === null) this.expectedOmaId = parsed.omaId
      this.status = parsed
      this.omaId = this.status.omaId
      this._maybeConnected()
    } catch (error) {
      this._fail(error)
    }
  }

  _onNotifyState(peripheral, characteristic, notifying) {
    if (!this._isActivePeripheral(peripheral) || !sameUuid(characteristic?.uuid, BLE.EVENT_UUID)) {
      return
    }

    if (notifying !== true) {
      this._fail(new Error('oma event notifications disabled'))
      return
    }

    this.notifying = true
    this._maybeConnected()
  }

  _onNotify(peripheral, characteristic, data) {
    if (
      !this._isActivePeripheral(peripheral) ||
      this.state !== 'connected' ||
      !this.status ||
      !this.notifying ||
      !sameUuid(characteristic?.uuid, BLE.EVENT_UUID) ||
      !data
    ) {
      return
    }
    try {
      const frame = this.reassembler.push(Buffer.from(data))
      if (frame) this.onEvent(frame)
    } catch (error) {
      this._fail(error)
    }
  }

  _onWrite(peripheral, characteristic) {
    if (
      !this._isActivePeripheral(peripheral) ||
      !this.outbound ||
      !sameUuid(characteristic?.uuid, BLE.COMMAND_UUID)
    ) {
      return
    }

    this._clearWriteTimer()
    this.outbound.index++
    if (this.outbound.index < this.outbound.fragments.length) {
      this._writeNextFragment()
      return
    }

    const { resolve } = this.outbound
    this.outbound = null
    this._advanceTransferId()
    resolve()
  }

  _writeNextFragment() {
    this._clearWriteTimer()
    const generation = ++this.writeGeneration
    this.writeTimer = this.setWriteTimer(() => {
      if (generation !== this.writeGeneration) return
      this.writeTimer = null
      this._fail(new Error('oma BLE write response timeout'))
    }, TIMEOUTS_MS.BLE_ACK)
    try {
      this.peripheral.write(
        this.commandCharacteristic,
        this.outbound.fragments[this.outbound.index],
        true
      )
    } catch (error) {
      this._fail(error)
    }
  }

  _onDisconnect(peripheral) {
    if (this.destroyed || this.failed) return
    if (peripheral && this.peripheral === null) return
    if (peripheral && peripheral !== this.peripheral) return

    const omaId = this.omaId
    this._cancelOutbound(new Error('oma BLE disconnected'))
    this.reassembler.reset()
    this.generation++
    this._clearGatt()
    this.nextTransferId = 1
    this._setState('disconnected', { omaId })
    this._scheduleReconnect()
  }

  _maybeConnected() {
    if (
      this.destroyed ||
      this.failed ||
      !this.peripheral ||
      !this.status ||
      !this.notifying ||
      this.state === 'connected'
    ) {
      return
    }
    this._setState('connected', { omaId: this.omaId, status: this.status })
    this.reconnectAttempt = 0
  }

  _rejectCandidate(omaId) {
    const peripheral = this.peripheral
    this.generation++
    if (peripheral && this.central) this._callNative(() => this.central.disconnect(peripheral))
    try {
      peripheral?.destroy()
    } catch (error) {
      this.onError(error)
    }
    this._clearGatt()
    this._setState('candidate-rejected', { omaId })
    this._scheduleReconnect()
  }

  _clearGatt() {
    this.peripheral = null
    this.selected = null
    this.service = null
    this.commandCharacteristic = null
    this.eventCharacteristic = null
    this.statusCharacteristic = null
    this.status = null
    this.omaId = null
    this.notifying = false
  }

  _scheduleReconnect() {
    if (this.destroyed || this.reconnectTimer !== null || this.central?.state !== 'poweredOn') {
      return
    }
    const delay = Math.min(1000 * 2 ** this.reconnectAttempt++, 8000)
    const generation = this.generation
    this._setState('reconnecting', { delay })
    this.reconnectTimer = this.setReconnectTimer(() => {
      if (this.destroyed || generation !== this.generation) return
      this.reconnectTimer = null
      this._startScan()
    }, delay)
  }

  _clearReconnectTimer() {
    if (this.reconnectTimer !== null) this.clearReconnectTimer(this.reconnectTimer)
    this.reconnectTimer = null
  }

  _isActivePeripheral(peripheral) {
    return !this.destroyed && !this.failed && this.peripheral === peripheral
  }

  _callNative(operation) {
    try {
      operation()
      return true
    } catch (error) {
      this._fail(error)
      return false
    }
  }

  _fail(error) {
    if (this.destroyed || this.failed) return
    const omaId = this.omaId
    this.failed = true
    this._cancelOutbound(error)
    this._releaseResources()
    this._setState('error', { error, omaId })
    this.onError(error)
  }

  _cancelOutbound(error) {
    if (!this.outbound) return
    const { reject } = this.outbound
    this.outbound = null
    this._clearWriteTimer()
    this._advanceTransferId()
    reject(error)
  }

  _clearWriteTimer() {
    this.writeGeneration++
    if (this.writeTimer === null) return
    this.clearWriteTimer(this.writeTimer)
    this.writeTimer = null
  }

  _advanceTransferId() {
    this.nextTransferId = this.nextTransferId === 0xffff ? 1 : this.nextTransferId + 1
  }

  _releaseResources() {
    const central = this.central
    const peripheral = this.peripheral
    let firstError = null
    const attempt = (operation) => {
      try {
        operation()
      } catch (error) {
        if (firstError === null) firstError = error
      }
    }

    attempt(() => this.reassembler.reset())
    this._clearWriteTimer()

    if (this.scanning && central) attempt(() => central.stopScan())
    this.scanning = false

    if (peripheral) {
      if (central) attempt(() => central.disconnect(peripheral))
      attempt(() => peripheral.destroy())
    }

    if (central) attempt(() => central.destroy())
    this.peripheral = null
    this.central = null
    this.selected = null
    this.service = null
    this.commandCharacteristic = null
    this.eventCharacteristic = null
    this.statusCharacteristic = null
    this.status = null
    this.omaId = null
    this.notifying = false
    return firstError
  }

  _setState(state, details = {}) {
    this.state = state
    this.onState({ state, ...details })
  }
}

function parseStatus(data) {
  const bytes = Buffer.from(data || [])
  if (bytes.length !== STATUS.BYTES) throw new Error('invalid oma status length')
  if (bytes[0] !== PROTOCOL_VERSION) throw new Error('unsupported oma status version')

  const omaId = bytes.subarray(1, 17).toString('hex')
  if (/^0+$/.test(omaId)) throw new Error('invalid zero oma id')
  if ((bytes[21] & ~0x03) !== 0) throw new Error('invalid oma status flags')
  if (bytes[22] > 100 || bytes[23] > 100) throw new Error('invalid oma status range')

  return {
    version: bytes[0],
    omaId,
    firmwareMajor: bytes[17],
    firmwareMinor: bytes[18],
    firmwarePatch: bytes[19],
    stateSchema: bytes[20],
    flags: bytes[21],
    mood: bytes[22],
    energy: bytes[23],
    friendCount: bytes.readUInt16BE(24)
  }
}

function findCharacteristic(characteristics, uuid) {
  return characteristics.find((characteristic) => sameUuid(characteristic.uuid, uuid)) || null
}

function sameUuid(left, right) {
  return typeof left === 'string' && left.toLowerCase() === right.toLowerCase()
}

function supportsAppleBluetooth(platform) {
  return platform === 'darwin'
}

function createAppleCentral() {
  const { Central } = require('bare-bluetooth-apple')
  return new Central()
}

function createFragmentReassembler(options) {
  return new FragmentReassembler(options)
}

function noop() {}

module.exports = { BleLink, parseStatus, supportsAppleBluetooth }
