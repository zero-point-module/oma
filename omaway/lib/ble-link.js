const { BLE, PROTOCOL_VERSION, STATUS } = require('./protocol-constants')

class BleLink {
  constructor({
    createCentral = createAppleCentral,
    onState = noop,
    onEvent = noop,
    onError = noop
  } = {}) {
    this.createCentral = createCentral
    this.onState = onState
    this.onEvent = onEvent
    this.onError = onError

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
  }

  start() {
    if (this.central || this.destroyed) return

    const central = this.createCentral()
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
    this._releaseResources()
    this._setState('destroyed')
  }

  _onStateChange(state) {
    if (this.destroyed || this.failed) return

    if (state === 'poweredOn') {
      this._startScan()
      return
    }

    if (this.selected || this.peripheral) {
      this._fail(new Error(`bluetooth state changed to ${state}`))
      return
    }

    if (this.scanning) this.central.stopScan()
    this.scanning = false
    this._setState('waiting-for-bluetooth', { bluetoothState: state })
  }

  _startScan() {
    if (this.scanning || this.selected || this.destroyed || this.failed) return

    this.central.startScan([BLE.SERVICE_UUID], { allowDuplicates: false })
    this.scanning = true
    this._setState('scanning')
  }

  _onDiscover(peripheral) {
    if (!this.scanning || this.selected || this.destroyed || this.failed) return

    this.central.stopScan()
    this.scanning = false
    this.selected = peripheral
    this._setState('connecting', { peripheralId: peripheral.id })
    this.central.connect(peripheral)
  }

  _onConnect(peripheral) {
    if (this.destroyed || this.failed || peripheral.id !== this.selected?.id) return

    this.peripheral = peripheral
    peripheral.on('servicesDiscover', (services) => this._onServicesDiscover(peripheral, services))
    peripheral.on('characteristicsDiscover', (service, characteristics) =>
      this._onCharacteristicsDiscover(peripheral, service, characteristics)
    )
    peripheral.on('read', (characteristic, data) => this._onRead(peripheral, characteristic, data))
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
    peripheral.discoverServices([BLE.SERVICE_UUID])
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
    this.peripheral.discoverCharacteristics(service, [
      BLE.COMMAND_UUID,
      BLE.EVENT_UUID,
      BLE.STATUS_UUID
    ])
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

    this.peripheral.read(this.statusCharacteristic)
    this.peripheral.subscribe(this.eventCharacteristic)
  }

  _onRead(peripheral, characteristic, data) {
    if (!this._isActivePeripheral(peripheral) || !sameUuid(characteristic?.uuid, BLE.STATUS_UUID)) {
      return
    }

    try {
      this.status = parseStatus(data)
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
    this.onEvent(Buffer.from(data))
  }

  _onDisconnect(peripheral) {
    if (this.destroyed || this.failed) return
    if (peripheral && this.peripheral && peripheral.id !== this.peripheral.id) return

    const omaId = this.omaId
    this.peripheral = null
    this.selected = null
    this.service = null
    this.commandCharacteristic = null
    this.eventCharacteristic = null
    this.statusCharacteristic = null
    this.status = null
    this.omaId = null
    this.notifying = false
    this._setState('disconnected', { omaId })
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
  }

  _isActivePeripheral(peripheral) {
    return !this.destroyed && !this.failed && this.peripheral === peripheral
  }

  _fail(error) {
    if (this.destroyed || this.failed) return
    const omaId = this.omaId
    this.failed = true
    this._releaseResources()
    this._setState('error', { error, omaId })
    this.onError(error)
  }

  _releaseResources() {
    const central = this.central
    const peripheral = this.peripheral

    if (this.scanning) central?.stopScan()
    this.scanning = false

    if (peripheral) {
      central?.disconnect(peripheral)
      peripheral.destroy()
    }

    central?.destroy()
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

function noop() {}

module.exports = { BleLink, parseStatus, supportsAppleBluetooth }
