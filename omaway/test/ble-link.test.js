const { test } = require('brittle')
const os = require('bare-os')
const path = require('bare-path')
const { BLE, PROTOCOL_VERSION } = require('../lib/protocol-constants')
const App = require('../app')

class FakeEmitter {
  constructor() {
    this.listeners = new Map()
  }

  on(event, listener) {
    const listeners = this.listeners.get(event) || []
    listeners.push(listener)
    this.listeners.set(event, listeners)
    return this
  }

  emit(event, ...args) {
    for (const listener of this.listeners.get(event) || []) listener(...args)
  }
}

class FakeCentral extends FakeEmitter {
  constructor() {
    super()
    this.state = 'poweredOn'
    this.scan = null
    this.stopCount = 0
    this.connectTarget = null
    this.disconnectTarget = null
    this.destroyed = false
  }

  startScan(serviceUUIDs, options) {
    this.scan = { serviceUUIDs, options }
  }

  stopScan() {
    this.stopCount++
  }

  connect(peripheral) {
    this.connectTarget = peripheral
  }

  disconnect(peripheral) {
    this.disconnectTarget = peripheral
  }

  destroy() {
    this.destroyed = true
  }
}

class FakePeripheral extends FakeEmitter {
  constructor(id) {
    super()
    this.id = id
    this.services = null
    this.characteristics = null
    this.readTarget = null
    this.subscribeTarget = null
    this.destroyed = false
  }

  discoverServices(serviceUUIDs) {
    this.services = serviceUUIDs
  }

  discoverCharacteristics(service, characteristicUUIDs) {
    this.characteristics = { service, characteristicUUIDs }
  }

  read(characteristic) {
    this.readTarget = characteristic
  }

  subscribe(characteristic) {
    this.subscribeTarget = characteristic
  }

  destroy() {
    this.destroyed = true
  }
}

test('apple bluetooth support is limited to darwin', (t) => {
  const { supportsAppleBluetooth } = require('../lib/ble-link')

  t.is(typeof supportsAppleBluetooth, 'function')
  if (typeof supportsAppleBluetooth !== 'function') return
  t.ok(supportsAppleBluetooth('darwin'))
  t.not(supportsAppleBluetooth('linux'))
  t.not(supportsAppleBluetooth('win32'))
})

test('ble link reaches connected state through the oma gatt service', (t) => {
  let BleLink

  try {
    ;({ BleLink } = require('../lib/ble-link'))
  } catch (error) {
    t.fail(`ble link is not available: ${error.code}`)
    return
  }

  const central = new FakeCentral()
  const states = []
  const events = []
  const link = new BleLink({
    createCentral: () => central,
    onState: (state) => states.push(state),
    onEvent: (event) => events.push(event)
  })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }
  const statusValue = makeStatus()

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  t.alike(central.scan, {
    serviceUUIDs: [BLE.SERVICE_UUID],
    options: { allowDuplicates: false }
  })
  t.is(central.stopCount, 1)
  t.is(central.connectTarget, discovered)
  t.alike(peripheral.services, [BLE.SERVICE_UUID])
  t.is(peripheral.characteristics.service, service)
  t.alike(peripheral.characteristics.characteristicUUIDs, [
    BLE.COMMAND_UUID,
    BLE.EVENT_UUID,
    BLE.STATUS_UUID
  ])
  t.is(peripheral.readTarget, status)
  t.is(peripheral.subscribeTarget, event)

  peripheral.emit('notify', event, Buffer.from([9]))
  t.alike(events, [])

  peripheral.emit('read', status, statusValue)
  t.not(link.state, 'connected')
  peripheral.emit('notifyState', event, true)

  t.is(link.state, 'connected')
  t.is(link.omaId, '000102030405060708090a0b0c0d0e0f')

  const notification = Buffer.from([1, 2, 3])
  peripheral.emit('notify', event, notification)
  t.alike(events, [notification])

  central.emit('disconnect', peripheral)
  t.is(link.state, 'disconnected')

  link.destroy()
  t.ok(central.destroyed)
  t.alike(
    states.map((entry) => entry.state),
    [
      'scanning',
      'connecting',
      'discovering-services',
      'discovering-characteristics',
      'connected',
      'disconnected',
      'destroyed'
    ]
  )
})

test('invalid oma status tears down the ble link', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const errors = []
  const events = []
  const link = new BleLink({
    createCentral: () => central,
    onError: (error) => errors.push(error),
    onEvent: (event) => events.push(event)
  })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, Buffer.alloc(1))

  t.is(link.state, 'error')
  t.is(errors.length, 1)
  t.is(central.disconnectTarget, peripheral)
  t.ok(peripheral.destroyed)
  t.ok(central.destroyed)

  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)
  peripheral.emit('notify', event, Buffer.from([1, 2, 3]))

  t.is(link.state, 'error')
  t.is(link.omaId, null)
  t.alike(events, [])
})

test('loss of notification subscription fails the connected link', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const states = []
  const errors = []
  const link = new BleLink({
    createCentral: () => central,
    onState: (state) => states.push(state),
    onError: (error) => errors.push(error)
  })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)
  t.is(link.state, 'connected')

  peripheral.emit('notifyState', event, false)

  t.is(link.state, 'error')
  t.is(errors.length, 1)
  t.is(states.at(-1).omaId, '000102030405060708090a0b0c0d0e0f')
  t.ok(central.destroyed)
})

test('bluetooth power loss fails the active link', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const states = []
  const errors = []
  const link = new BleLink({
    createCentral: () => central,
    onState: (state) => states.push(state),
    onError: (error) => errors.push(error)
  })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)
  t.is(link.state, 'connected')

  central.emit('stateChange', 'poweredOff')

  t.is(link.state, 'error')
  t.is(errors.length, 1)
  t.is(states.at(-1).omaId, '000102030405060708090a0b0c0d0e0f')
  t.ok(central.destroyed)
})

test(
  'app owns ble lifecycle and forwards link state through ipc',
  { timeout: 10000 },
  async (t) => {
    let callbacks = null
    let started = false
    let destroyed = false
    const bleLink = {
      start() {
        started = true
      },
      destroy() {
        destroyed = true
      }
    }
    const app = new App({
      dir: path.join(os.tmpdir(), `omaway-ble-app-${Date.now()}`),
      app: null,
      updates: false,
      version: '0.1.1',
      upgrade: 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy',
      name: 'omaway',
      createBleLink(options) {
        callbacks = options
        return bleLink
      }
    })
    const omaId = '000102030405060708090a0b0c0d0e0f'
    const states = []
    app.on('ble-state', (state) => states.push(state))

    try {
      await app.ready()
      t.ok(started, 'ble link started')
      if (!started || !callbacks) return

      const connected = waitForMessage(app, `ble connected: ${omaId}`)
      callbacks.onState({ state: 'connected', omaId })
      t.is(await connected, `ble connected: ${omaId}`)

      const notification = Buffer.from([1, 2, 3])
      const bleEvent = waitForEvent(app, 'ble-event')
      callbacks.onEvent(notification)
      t.alike(await bleEvent, notification)

      const disconnected = waitForMessage(app, `ble disconnected: ${omaId}`)
      callbacks.onState({ state: 'disconnected', omaId })
      t.is(await disconnected, `ble disconnected: ${omaId}`)

      const reconnected = waitForMessage(app, `ble connected: ${omaId}`)
      callbacks.onState({ state: 'connected', omaId })
      t.is(await reconnected, `ble connected: ${omaId}`)

      const failed = waitForMessage(app, `ble disconnected: ${omaId}`)
      callbacks.onState({ state: 'error', omaId, error: new Error('link failed') })
      t.is(await failed, `ble disconnected: ${omaId}`)
    } catch (error) {
      t.fail(error.message)
      return
    } finally {
      await app.close()
    }

    t.ok(destroyed, 'ble link destroyed')
    t.alike(
      states.map((state) => state.state),
      ['connected', 'disconnected', 'connected', 'error']
    )
  }
)

function discoverGatt(link, central, discovered, peripheral, service, characteristics) {
  link.start()
  central.emit('discover', discovered)
  central.emit('connect', peripheral)
  peripheral.emit('servicesDiscover', [service])
  peripheral.emit('characteristicsDiscover', service, characteristics)
}

function waitForMessage(app, expected) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      app.off('message', onmessage)
      reject(new Error(`message did not contain ${expected}`))
    }, 3000)

    function onmessage(message) {
      if (message !== expected) return
      clearTimeout(timer)
      app.off('message', onmessage)
      resolve(message)
    }

    app.on('message', onmessage)
  })
}

function waitForEvent(app, event) {
  return new Promise((resolve) => app.once(event, resolve))
}

function makeStatus() {
  const status = Buffer.alloc(26)
  status[0] = PROTOCOL_VERSION
  Buffer.from('000102030405060708090a0b0c0d0e0f', 'hex').copy(status, 1)
  status[17] = 1
  status[20] = 1
  status[22] = 50
  status[23] = 50
  status.writeUInt16BE(2, 24)
  return status
}
