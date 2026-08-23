const { test } = require('brittle')
const { BLE } = require('../lib/protocol-constants')

class EventEmitter {
  constructor() {
    this.events = new Map()
  }
  on(name, fn) {
    const list = this.events.get(name) || []
    list.push(fn)
    this.events.set(name, list)
    return this
  }
  emit(name, ...args) {
    for (const fn of this.events.get(name) || []) fn(...args)
  }
}

const OMA = '000102030405060708090a0b0c0d0e0f'
const OTHER = '101112131415161718191a1b1c1d1e1f'

class Central extends EventEmitter {
  constructor() {
    super()
    this.state = 'poweredOn'
    this.scans = 0
    this.stops = 0
    this.disconnects = []
  }
  startScan() {
    this.scans++
  }
  stopScan() {
    this.stops++
  }
  connect(p) {
    this.target = p
  }
  disconnect(p) {
    this.disconnects.push(p)
  }
  destroy() {}
}
class Peripheral extends EventEmitter {
  constructor(id) {
    super()
    this.id = id
  }
  discoverServices() {}
  discoverCharacteristics() {}
  read() {}
  subscribe() {}
  destroy() {
    this.destroyed = true
  }
}
function status(id) {
  const value = Buffer.alloc(26)
  value[0] = 1
  Buffer.from(id, 'hex').copy(value, 1)
  return value
}
function gatt(link, central, p) {
  const advertised = { id: p.id }
  const service = { uuid: BLE.SERVICE_UUID }
  const command = { uuid: BLE.COMMAND_UUID }
  const event = { uuid: BLE.EVENT_UUID }
  const stat = { uuid: BLE.STATUS_UUID }
  link.start()
  central.emit('discover', advertised)
  central.emit('connect', p)
  p.emit('servicesDiscover', [service])
  p.emit('characteristicsDiscover', service, [command, event, stat])
  return { event, stat }
}

test('Task 16 selected Oma rejects mismatch and reconnects with bounded injected delays', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new Central()
  const timers = []
  const states = []
  const link = new BleLink({
    expectedOmaId: OMA,
    createCentral: () => central,
    setReconnectTimer(fn, delay) {
      const timer = { fn, delay }
      timers.push(timer)
      return timer
    },
    clearReconnectTimer(timer) {
      timer.cleared = true
    },
    onState: (s) => states.push(s)
  })
  const p = new Peripheral('wrong')
  const chars = gatt(link, central, p)
  p.emit('notifyState', chars.event, true)
  p.emit('read', chars.stat, status(OTHER))
  t.not(states.some((s) => s.state === 'connected'))
  t.ok(states.some((s) => s.state === 'candidate-rejected'))
  t.is(timers[0].delay, 1000)
  central.emit('disconnect', p)
  t.is(timers.length, 1)
  timers[0].fn()
  t.is(central.scans, 2)
  link.scanning = false
  link._onDisconnect(null)
  t.is(timers[1].delay, 2000)
  timers[1].fn()
  link.scanning = false
  link._onDisconnect(null)
  t.is(timers[2].delay, 4000)
  timers[2].fn()
  link.scanning = false
  link._onDisconnect(null)
  t.is(timers[3].delay, 8000)
  timers[3].fn()
  link.scanning = false
  link._onDisconnect(null)
  t.is(timers[4].delay, 8000)
  link.destroy()
  t.ok(timers[4].cleared)
  timers[4].fn()
  t.is(central.scans, 5)
})

test('Task 16 automatic selection locks first validated Oma and resets reconnect delay', (t) => {
  const { BleLink } = require('../lib/ble-link')
  const central = new Central()
  const timers = []
  const states = []
  const link = new BleLink({
    createCentral: () => central,
    setReconnectTimer(fn, delay) {
      const timer = { fn, delay }
      timers.push(timer)
      return timer
    },
    clearReconnectTimer() {},
    onState: (s) => states.push(s)
  })
  const p = new Peripheral('first')
  const chars = gatt(link, central, p)
  p.emit('read', chars.stat, status(OMA))
  p.emit('notifyState', chars.event, true)
  t.is(link.expectedOmaId, OMA)
  t.is(states.at(-1).state, 'connected')
  link._onDisconnect(p)
  t.is(timers[0].delay, 1000)
  link.destroy()
})

test('Task 16 worker config and structured status are strict round trips', (t) => {
  const {
    validateWorkerConfig,
    encodeWorkerConfig,
    decodeWorkerConfig
  } = require('../lib/worker-config')
  const base = { role: 'publisher', world: null, storage: '/tmp/task16', updates: false, oma: OMA }
  t.is(decodeWorkerConfig(encodeWorkerConfig(base)).oma, OMA)
  t.is(validateWorkerConfig({ ...base, oma: null }).oma, null)
  t.exception(() => validateWorkerConfig({ ...base, oma: OTHER.toUpperCase() }))
  const {
    WORKER_MESSAGE_TYPES,
    encodeWorkerMessage,
    decodeWorkerMessage
  } = require('../lib/worker-protocol')
  const payload = {
    role: 'publisher',
    worldKey: require('../lib/world-key').encodeWorldKey(Buffer.alloc(32, 1)),
    selectedOma: OMA,
    connectedOma: 'none',
    ble: 'reconnecting',
    updater: 'disabled',
    world: 'offline',
    worldPeers: 0,
    pendingInteractions: 0,
    version: '0.1.1'
  }
  t.alike(
    decodeWorkerMessage(encodeWorkerMessage(WORKER_MESSAGE_TYPES.STATUS, payload)).payload,
    payload
  )
  t.exception(() =>
    encodeWorkerMessage(WORKER_MESSAGE_TYPES.STATUS, { ...payload, worldPeers: -1 })
  )
  t.exception(() => encodeWorkerMessage(WORKER_MESSAGE_TYPES.STATUS, { ...payload, secret: 'no' }))
})

test('Task 16 status view suppresses equal duplicates and formats deterministically', (t) => {
  const { createStatusView, formatStatus } = require('../lib/status-view')
  const emitted = []
  const view = createStatusView((s) => emitted.push(s))
  const value = {
    role: 'reader',
    worldKey: require('../lib/world-key').encodeWorldKey(Buffer.alloc(32, 2)),
    selectedOma: 'automatic',
    connectedOma: 'none',
    ble: 'waiting',
    updater: 'idle',
    world: 'blocked',
    worldPeers: 0,
    pendingInteractions: 0,
    version: '1.0.0'
  }
  view.publish(value)
  view.publish({ ...value })
  t.is(emitted.length, 1)
  t.is(
    formatStatus(value),
    `role=reader world=${value.worldKey} selectedOma=automatic connectedOma=none ble=waiting updater=idle worldState=blocked worldPeers=0 pendingInteractions=0 version=1.0.0`
  )
})
