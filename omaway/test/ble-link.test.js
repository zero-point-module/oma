const { test } = require('brittle')
const os = require('bare-os')
const path = require('bare-path')
const createTestnet = require('hyperdht/testnet')
const { fragmentFrame } = require('../lib/ble-codec')
const {
  BLE,
  ERROR_CODES,
  FLAGS,
  INTERACTIONS,
  MESSAGE_TYPES,
  PROTOCOL_VERSION,
  TIMEOUTS_MS
} = require('../lib/protocol-constants')
const { decodeFrame, encodeFrame } = require('../lib/protocol-codec')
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
    this.writes = []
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

  write(characteristic, data, withResponse) {
    this.writes.push({ characteristic, data: Buffer.from(data), withResponse })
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

test('ble link fails closed when central creation throws', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const failure = new Error('central creation failed')
  const states = []
  const errors = []
  const link = new BleLink({
    createCentral() {
      throw failure
    },
    onState: (state) => states.push(state),
    onError: (error) => errors.push(error)
  })

  try {
    link.start()
  } catch (error) {
    t.fail(`central creation error escaped: ${error.message}`)
    return
  }

  t.is(link.state, 'error')
  t.is(errors[0], failure)
  t.alike(
    states.map((state) => state.state),
    ['error']
  )
})

test('ble link teardown is best effort after native exceptions', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const errors = []
  const calls = []
  const link = new BleLink({
    createCentral: () => central,
    onError: (error) => errors.push(error)
  })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }
  const stopError = new Error('stop scan failed')

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  link.scanning = true
  central.stopScan = () => {
    calls.push('stopScan')
    throw stopError
  }
  central.disconnect = () => {
    calls.push('disconnect')
    throw new Error('disconnect failed')
  }
  peripheral.destroy = () => {
    calls.push('peripheral.destroy')
    throw new Error('peripheral destroy failed')
  }
  central.destroy = () => {
    calls.push('central.destroy')
    throw new Error('central destroy failed')
  }

  try {
    link.destroy()
  } catch (error) {
    t.fail(`teardown error escaped: ${error.message}`)
    return
  }

  t.alike(calls, ['stopScan', 'disconnect', 'peripheral.destroy', 'central.destroy'])
  t.is(errors[0], stopError)
  t.is(link.state, 'destroyed')
  t.is(link.central, null)
  t.is(link.peripheral, null)
})

test('ble link fails closed when native setup operations throw', (t) => {
  const cases = [
    [
      'startScan',
      ({ link, central }, failure) => {
        central.startScan = () => {
          throw failure
        }
        link.start()
      }
    ],
    [
      'stopScan',
      ({ link, central, discovered }, failure) => {
        link.start()
        central.stopScan = () => {
          throw failure
        }
        central.emit('discover', discovered)
      }
    ],
    [
      'connect',
      ({ link, central, discovered }, failure) => {
        link.start()
        central.connect = () => {
          throw failure
        }
        central.emit('discover', discovered)
      }
    ],
    [
      'discoverServices',
      ({ link, central, discovered, peripheral }, failure) => {
        link.start()
        central.emit('discover', discovered)
        peripheral.discoverServices = () => {
          throw failure
        }
        central.emit('connect', peripheral)
      }
    ],
    [
      'discoverCharacteristics',
      ({ link, central, discovered, peripheral, service }, failure) => {
        link.start()
        central.emit('discover', discovered)
        central.emit('connect', peripheral)
        peripheral.discoverCharacteristics = () => {
          throw failure
        }
        peripheral.emit('servicesDiscover', [service])
      }
    ],
    [
      'read',
      ({ link, central, discovered, peripheral, service, characteristics }, failure) => {
        link.start()
        central.emit('discover', discovered)
        central.emit('connect', peripheral)
        peripheral.emit('servicesDiscover', [service])
        peripheral.read = () => {
          throw failure
        }
        peripheral.emit('characteristicsDiscover', service, characteristics)
      }
    ],
    [
      'subscribe',
      ({ link, central, discovered, peripheral, service, characteristics }, failure) => {
        link.start()
        central.emit('discover', discovered)
        central.emit('connect', peripheral)
        peripheral.emit('servicesDiscover', [service])
        peripheral.subscribe = () => {
          throw failure
        }
        peripheral.emit('characteristicsDiscover', service, characteristics)
      }
    ]
  ]

  for (const [name, run] of cases) {
    const errors = []
    const fixture = makeBleFixture((error) => errors.push(error))
    const failure = new Error(`${name} failed`)
    let escaped = null
    try {
      run(fixture, failure)
    } catch (error) {
      escaped = error
    }
    t.is(escaped, null, `${name} error escaped`)
    t.is(fixture.link.state, 'error', `${name} state`)
    t.is(errors[0], failure, `${name} error`)
  }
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

  const notification = makeInteractionRequest()
  for (const fragment of fragmentFrame(notification, 1)) {
    peripheral.emit('notify', event, fragment)
  }
  t.alike(events, [notification])

  central.emit('disconnect', peripheral)
  t.is(link.state, 'reconnecting')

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
      'reconnecting',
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

test('ble link emits only complete canonical notification frames', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const events = []
  const link = new BleLink({
    createCentral: () => central,
    onEvent: (event) => events.push(event)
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

  const frame = makeInteractionRequest()
  const fragments = fragmentFrame(frame, 1)
  for (const fragment of fragments.slice(0, -1)) {
    peripheral.emit('notify', event, fragment)
    t.alike(events, [])
  }
  peripheral.emit('notify', event, fragments.at(-1))
  t.alike(events, [frame])

  link.destroy()
})

test('ble link writes canonical frames as ordered fragments with response', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)

  t.is(typeof link.sendFrame, 'function')
  if (typeof link.sendFrame !== 'function') return

  const frame = makeInteractionRequest()
  const expected = fragmentFrame(frame, 1)
  const sent = link.sendFrame(frame)

  for (const [index, fragment] of expected.entries()) {
    t.is(peripheral.writes.length, index + 1)
    t.is(peripheral.writes[index].characteristic, command)
    t.alike(peripheral.writes[index].data, fragment)
    t.is(peripheral.writes[index].withResponse, true)
    peripheral.emit('write', command)
  }

  await sent
  link.destroy()
})

test('ble link rejects a second active outbound transfer', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)

  const frame = makeInteractionRequest()
  const fragments = fragmentFrame(frame, 1)
  const first = link.sendFrame(frame)
  let rejected = false

  try {
    link.sendFrame(frame)
    t.fail('second outbound transfer was accepted')
  } catch (error) {
    rejected = true
    t.is(error.message, 'oma BLE transfer is active')
  }
  if (!rejected) {
    link.destroy()
    return
  }
  t.is(peripheral.writes.length, 1)

  for (const fragment of fragments) {
    t.alike(peripheral.writes.at(-1).data, fragment)
    peripheral.emit('write', command)
  }
  await first
  link.destroy()
})

test('ble link rejects an outbound transfer when CoreBluetooth fails', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }
  const failure = new Error('write failed')

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)

  let rejected = null
  link.sendFrame(makeInteractionRequest()).catch((error) => {
    rejected = error
  })
  peripheral.emit('error', failure)
  await Promise.resolve()

  t.is(rejected, failure)
  t.is(link.state, 'error')
})

test('ble link fails closed when the native write call throws', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }
  const failure = new Error('native write failed')

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)
  peripheral.write = () => {
    throw failure
  }

  let rejected = null
  link.sendFrame(makeInteractionRequest()).catch((error) => {
    rejected = error
  })
  await Promise.resolve()

  t.is(rejected, failure)
  t.is(link.state, 'error')
  t.ok(central.destroyed)
})

test('ble link times out a missing CoreBluetooth write response', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  let scheduled = null
  const link = new BleLink({
    createCentral: () => central,
    setWriteTimer(callback, delay) {
      scheduled = { callback, delay, cleared: false }
      return scheduled
    },
    clearWriteTimer(timer) {
      timer.cleared = true
    }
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

  let rejected = null
  link.sendFrame(makeInteractionRequest()).catch((error) => {
    rejected = error
  })
  t.ok(scheduled, 'write-response timeout was not scheduled')
  if (!scheduled) return
  t.is(scheduled.delay, TIMEOUTS_MS.BLE_ACK)
  scheduled.callback()
  await Promise.resolve()

  t.is(rejected?.message, 'oma BLE write response timeout')
  t.is(link.state, 'error')
})

test('ble link ignores a stale write timeout after write progress', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const timers = []
  const link = new BleLink({
    createCentral: () => central,
    setWriteTimer(callback, delay) {
      const timer = { callback, delay, cleared: false }
      timers.push(timer)
      return timer
    },
    clearWriteTimer(timer) {
      timer.cleared = true
    }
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

  const fragments = fragmentFrame(makeInteractionRequest(), 1)
  const sent = link.sendFrame(makeInteractionRequest())
  peripheral.emit('write', command)
  t.is(timers.length, 2)
  t.is(timers[0].cleared, true)
  timers[0].callback()
  t.is(link.state, 'connected')

  for (const fragment of fragments.slice(1)) peripheral.emit('write', command)
  await sent
  link.destroy()
})

test('ble link rejects an outbound transfer on disconnect', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)

  let rejected = null
  link.sendFrame(makeInteractionRequest()).catch((error) => {
    rejected = error
  })
  central.emit('disconnect', peripheral)
  await Promise.resolve()

  t.is(rejected?.message, 'oma BLE disconnected')
  t.is(link.state, 'reconnecting')
  peripheral.emit('write', command)
  t.is(link.state, 'reconnecting')
})

test('ble link rejects an outbound transfer on shutdown', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)

  let rejected = null
  link.sendFrame(makeInteractionRequest()).catch((error) => {
    rejected = error
  })
  link.destroy()
  await Promise.resolve()

  t.is(rejected?.message, 'oma BLE link destroyed')
  t.is(link.state, 'destroyed')
})

test('ble link wraps the outbound transfer id from 0xffff to 1', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)
  link.nextTransferId = 0xffff

  const frame = makeInteractionRequest()
  const first = link.sendFrame(frame)
  t.is(peripheral.writes[0].data.readUInt16BE(2), 0xffff)
  for (const fragment of fragmentFrame(frame, 0xffff)) peripheral.emit('write', command)
  await first

  const second = link.sendFrame(frame)
  t.is(peripheral.writes.at(-1).data.readUInt16BE(2), 1)
  for (const fragment of fragmentFrame(frame, 1)) peripheral.emit('write', command)
  await second
  link.destroy()
})

test('ble link ignores stale write events after transfer completion', async (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const link = new BleLink({ createCentral: () => central })
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const status = { uuid: BLE.STATUS_UUID }

  discoverGatt(link, central, discovered, peripheral, service, [command, event, status])
  peripheral.emit('read', status, makeStatus())
  peripheral.emit('notifyState', event, true)

  const frame = makeInteractionRequest()
  const sent = link.sendFrame(frame)
  for (const fragment of fragmentFrame(frame, 1)) peripheral.emit('write', command)
  await sent
  const writeCount = peripheral.writes.length

  peripheral.emit('write', command)
  t.is(peripheral.writes.length, writeCount)
  t.is(link.state, 'connected')
  link.destroy()
})

test('ble link resets reassembly state on disconnect and shutdown', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  let resetCount = 0
  const reassembler = {
    push() {
      return null
    },
    reset() {
      resetCount++
    }
  }
  const link = new BleLink({
    createCentral: () => central,
    createReassembler: () => reassembler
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
  link.nextTransferId = 42
  central.emit('disconnect', peripheral)
  t.is(resetCount, 1)
  t.is(link.nextTransferId, 1)

  link.destroy()
  t.is(resetCount, 2)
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

test('bluetooth power loss waits and resumes selection', (t) => {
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

  t.is(link.state, 'waiting-for-bluetooth')
  t.is(errors.length, 0)
  t.is(states.at(-1).bluetoothState, 'poweredOff')
  t.absent(central.destroyed)

  central.emit('stateChange', 'poweredOn')
  t.is(link.state, 'scanning')
})

test(
  'app owns ble lifecycle and forwards link state through ipc',
  { timeout: 10000 },
  async (t) => {
    const testnet = await createTestnet(3, { host: '127.0.0.1' })
    const bootstrap = testnet.bootstrap.map(({ host, port }) => ({ host, port }))
    const storage = path.join(os.tmpdir(), `omaway-ble-app-${Date.now()}`)
    let callbacks = null
    let started = false
    let destroyed = false
    let writtenFrame = null
    const bleLink = {
      start() {
        started = true
      },
      destroy() {
        destroyed = true
      },
      sendFrame(frame) {
        writtenFrame = Buffer.from(frame)
        return Promise.resolve()
      }
    }
    const app = new App({
      dir: storage,
      config: { role: 'publisher', world: null, oma: null, storage, updates: false, bootstrap },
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

      const notification = makeInteractionRequest()
      const bleEvent = waitForEvent(app, 'ble-event')
      callbacks.onEvent(notification)
      t.alike(await bleEvent, notification)
      await waitFor(() => writtenFrame !== null)
      const request = decodeFrame(notification)
      const response = decodeFrame(writtenFrame)
      t.is(response.type, MESSAGE_TYPES.ERROR)
      t.is(response.payload.errorCode, ERROR_CODES.DESTINATION_UNAVAILABLE)
      t.alike(response.payload.relatedSourceId, request.sourceId)
      t.alike(response.payload.relatedMessageId, request.messageId)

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
      await testnet.destroy()
    }

    t.ok(destroyed, 'ble link destroyed')
    t.alike(
      states.map((state) => state.state),
      ['connected', 'disconnected', 'connected', 'error']
    )
  }
)

function waitFor(predicate, timeout = 3000) {
  return new Promise((resolve, reject) => {
    const started = Date.now()
    const poll = () => {
      if (predicate()) return resolve()
      if (Date.now() - started >= timeout) return reject(new Error('condition did not become true'))
      setTimeout(poll, 10)
    }
    poll()
  })
}

function discoverGatt(link, central, discovered, peripheral, service, characteristics) {
  link.start()
  central.emit('discover', discovered)
  central.emit('connect', peripheral)
  peripheral.emit('servicesDiscover', [service])
  peripheral.emit('characteristicsDiscover', service, characteristics)
}

function makeBleFixture(onError) {
  const { BleLink } = require('../lib/ble-link')
  const central = new FakeCentral()
  const discovered = { id: 'peripheral-a' }
  const peripheral = new FakePeripheral('peripheral-a')
  const service = { uuid: BLE.SERVICE_UUID }
  const characteristics = [
    { uuid: BLE.COMMAND_UUID },
    { uuid: BLE.EVENT_UUID },
    { uuid: BLE.STATUS_UUID }
  ]
  const link = new BleLink({ createCentral: () => central, onError })
  return { link, central, discovered, peripheral, service, characteristics }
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

function waitForEvent(app, event, timeout = 3000) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error(`${event} did not arrive`)), timeout)
    app.once(event, (value) => {
      clearTimeout(timer)
      resolve(value)
    })
  })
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

function makeInteractionRequest() {
  return encodeFrame({
    version: PROTOCOL_VERSION,
    type: MESSAGE_TYPES.INTERACTION_REQUEST,
    flags: FLAGS.ACK_REQUIRED,
    messageId: Buffer.from('0000000100000001', 'hex'),
    sourceId: Buffer.from('000102030405060708090a0b0c0d0e0f', 'hex'),
    destinationId: Buffer.from('101112131415161718191a1b1c1d1e1f', 'hex'),
    payload: { interactionType: INTERACTIONS.GREET }
  })
}
