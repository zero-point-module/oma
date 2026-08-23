const PearRuntime = require('pear-runtime')
const Corestore = require('corestore')
const Hyperswarm = require('hyperswarm')
const goodbye = require('graceful-goodbye')
const FramedStream = require('framed-stream')
const path = require('bare-path')
const { Writable } = require('streamx')
const { isBareKit } = require('which-runtime')
const { HOST_MESSAGE_TYPES, decodeHostMessage } = require('../lib/host-protocol')
const { WORKER_MESSAGE_TYPES, encodeWorkerMessage } = require('../lib/worker-protocol')
const { decodeWorkerConfig } = require('../lib/worker-config')
const { encodeWorldKey } = require('../lib/world-key')
const { openWorldStore } = require('../lib/world-store')
const { createPublisherWorldLog, createReaderWorldLog } = require('../lib/world-log')
const { createPublisherWorldDelivery } = require('../lib/world-delivery')
const { allocateBleOperationId } = require('../lib/ble-operation-id')
const { BleDelivery } = require('../lib/ble-delivery')
const { RoutingTable } = require('../lib/routing-table')
const { Router } = require('../lib/router')
const { InteractionCoordinator } = require('../lib/interaction-coordinator')
const { WorldNetwork } = require('../lib/world-network')
const { createStatusView } = require('../lib/status-view')
const { createMessageIdGenerator } = require('../lib/message-id')
const { reservePearSend, cancelPearSend, commitPearSend } = require('../lib/pear-channel')
const {
  createAckFrame,
  createErrorFrame,
  createInteractionResultFrame,
  createPeerListFrame,
  createWorldEventFrame
} = require('../lib/frame-factory')
const pkg = require('../package.json')

const argv = (index) => Bare.argv[index + (isBareKit ? 0 : 2)]
const config = decodeWorkerConfig(argv(0))
const updaterConfig = {
  updates: config.updates,
  version: argv(1),
  upgrade: argv(2),
  name: argv(3),
  dir: config.storage,
  app: argv(4)
}
const pipe = new FramedStream(Bare.IPC, { bits: 16 })
let world = null
let updaterStore = null
let updaterSwarm = null
let pear = null
let connectedOmaId = null
let bleDelivery = null
let worldNetwork = null
let routes = null
let router = null
let interactionCoordinator = null
let worldLog = null
let publisherWorldDelivery = null
let localRouteOwner = null
let closePromise = null
let shutdownRequested = false
let nextBleOperationId = 1
const pendingBleWrites = new Map()
const messageIds = createMessageIdGenerator()
const routerDuplicates = new Map()
const routerWorldState = { lastWorldSequence: 0n }
let canonicalWorldKey = null
let bleState = 'waiting'
let updaterState = config.updates === false ? 'disabled' : 'idle'
let worldState = 'blocked'
let worldPeers = 0
let bleLifecycleGeneration = 0
let bleLifecycleTail = Promise.resolve()
const statusView = createStatusView((status) => send(WORKER_MESSAGE_TYPES.STATUS, status))

goodbye(() => close())
start().catch((error) => startupFailed(error))

async function start() {
  updaterStore = new Corestore(path.join(config.storage, 'pear-runtime', 'corestore'))
  await withTimeout(
    updaterStore.ready().then(() => updaterStore),
    5000,
    (lateStore) => lateStore.close()
  )

  const openingWorld = openWorldStore({
    storage: path.join(config.storage, 'world', 'corestore'),
    role: config.role,
    worldKey: config.world
  })
  world = await withTimeout(openingWorld, 5000, (lateWorld) => lateWorld.close())

  updaterSwarm = new Hyperswarm()
  pear = new PearRuntime({ ...updaterConfig, swarm: updaterSwarm, store: updaterStore })
  pear.updater.on('error', (error) => {
    updaterState = 'error'
    publishStatus()
    console.error(error)
  })
  pear.updater.on('updating', () => {
    updaterState = 'updating'
    publishStatus()
    send(WORKER_MESSAGE_TYPES.PEAR_UPDATING)
  })
  pear.updater.on('updated', () => {
    updaterState = 'updated'
    publishStatus()
    send(WORKER_MESSAGE_TYPES.PEAR_UPDATED)
  })

  if (updaterConfig.updates !== false) {
    updaterSwarm.on('connection', (connection) => updaterStore.replicate(connection))
    updaterSwarm.join(pear.updater.drive.core.discoveryKey, { client: true, server: false })
  }

  pipe.on('data', (data) => {
    onmessage(data).catch((error) => {
      send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
        text: `worker message failed: ${error.message}`
      })
    })
  })

  canonicalWorldKey = encodeWorldKey(world.key)
  send(WORKER_MESSAGE_TYPES.WORLD_READY, {
    worldKey: canonicalWorldKey,
    publisher: config.role === 'publisher'
  })
  publishStatus()
}

async function startupFailed(error) {
  const code = startupErrorCode(error)
  await sendAndWait(WORKER_MESSAGE_TYPES.STARTUP_ERROR, {
    code,
    detail: boundedDetail(error?.message || String(error))
  })
  await close().catch(() => {})
}

async function onmessage(data) {
  let message
  try {
    message = decodeHostMessage(data)
  } catch (error) {
    send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, { text: `rejected host message: ${error.code}` })
    return
  }

  switch (message.type) {
    case HOST_MESSAGE_TYPES.APPLY_UPDATE:
      await pear.ready()
      await pear.updater.applyUpdate()
      updaterState = 'applied'
      publishStatus()
      send(WORKER_MESSAGE_TYPES.PEAR_UPDATE_APPLIED)
      return
    case HOST_MESSAGE_TYPES.BLE_CONNECTED: {
      if (config.oma !== null && config.oma !== message.payload.omaId) return
      if (connectedOmaId && connectedOmaId !== message.payload.omaId) return
      if (connectedOmaId) return
      const generation = ++bleLifecycleGeneration
      await serializeBleLifecycle(() => connectBle(message.payload.omaId, generation))
      if (generation === bleLifecycleGeneration && connectedOmaId === message.payload.omaId) {
        send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, { text: `ble connected: ${connectedOmaId}` })
      }
      return
    }
    case HOST_MESSAGE_TYPES.BLE_DISCONNECTED: {
      if (connectedOmaId === message.payload.omaId) {
        ++bleLifecycleGeneration
        await serializeBleLifecycle(() => disconnectBle())
      }
      send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
        text: `ble disconnected: ${message.payload.omaId}`
      })
      return
    }
    case HOST_MESSAGE_TYPES.BLE_WRITE_RESULT:
      onBleWriteResult(message.payload)
      return
    case HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST:
      if (config.role !== 'publisher') {
        send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
          text: '[world] mood-boost rejected code=PUBLISHER_ONLY'
        })
        return
      }
      if (!worldLog) throw new Error('world log is not ready')
      await worldLog.appendMoodBoost()
      return
    case HOST_MESSAGE_TYPES.SHUTDOWN:
      await shutdownFromHost()
      return
    case HOST_MESSAGE_TYPES.OMA_EVENT: {
      if (!bleDelivery || !router) return
      if (bleDelivery.receiveFrame(message.payload.frame)) return
      router.receiveLocal(message.payload.frame)
    }
  }
}

function serializeBleLifecycle(operation) {
  const result = bleLifecycleTail.then(operation, operation)
  bleLifecycleTail = result.catch(() => {})
  return result
}

async function connectBle(omaIdHex, generation) {
  const localOmaId = Buffer.from(omaIdHex, 'hex')
  if (
    localOmaId.length !== 16 ||
    localOmaId.every((byte) => byte === 0) ||
    localOmaId.toString('hex') !== omaIdHex
  ) {
    throw new Error('BLE Oma ID is invalid')
  }
  connectedOmaId = omaIdHex
  bleState = 'connected'
  worldState = 'starting'
  publishStatus()
  localRouteOwner = {}
  routes = new RoutingTable()
  routes.setLocal(omaIdHex, localRouteOwner)
  bleDelivery = new BleDelivery({ localOmaId, sendPhysical: sendBleFrame })
  publisherWorldDelivery = createPublisherWorldDelivery({
    bleDelivery,
    listRoutes: () => routes?.listPeers() || [],
    reservePearSend,
    commitPearSend,
    cancelPearSend
  })
  worldLog =
    config.role === 'publisher'
      ? createPublisherWorldLog({
          core: world.core,
          connectedOmaId: localOmaId,
          createWorldEventFrame,
          deliverWorldEvent: publisherWorldDelivery,
          onAuditError: reportWorldError,
          onInvalidBlock: reportWorldError
        })
      : createReaderWorldLog({
          core: world.core,
          deliverWorldEvent(frame) {
            return Promise.resolve(router?.receiveReplicatedWorldEvent(frame))
          },
          onInvalidBlock: reportWorldError
        })
  interactionCoordinator = new InteractionCoordinator({
    localOmaId,
    publisher: config.role === 'publisher',
    duplicates: routerDuplicates,
    messageIds,
    bleDelivery,
    reservePearSend,
    cancelPearSend,
    commitPearSend,
    createAckFrame,
    createErrorFrame,
    createInteractionResultFrame,
    appendAcceptedResult:
      config.role === 'publisher'
        ? (frame) => worldLog.appendAcceptedResult(frame)
        : () => Promise.resolve({ appended: false, reason: 'NOT_PUBLISHER' }),
    onStatus: publishStatus,
    onAuditError(error) {
      send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
        text: `accepted result audit failed: ${boundedDetail(error.message)}`
      })
    }
  })
  router = new Router({
    routes,
    bleDelivery,
    messageIds,
    reservePearSend,
    cancelPearSend,
    commitPearSend,
    createAckFrame,
    createErrorFrame,
    createPeerListFrame,
    duplicates: routerDuplicates,
    worldState: routerWorldState,
    interactionCoordinator,
    onResult(result) {
      if (!result.ok) {
        send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
          text: `${result.transport} ${result.purpose} failed: ${result.code}`
        })
      }
    }
  })
  await worldLog.ready()
  if (generation !== bleLifecycleGeneration || shutdownRequested) return
  let network = null
  network = new WorldNetwork({
    world,
    role: config.role,
    bootstrap: config.bootstrap?.length ? config.bootstrap : undefined,
    omawayVersion: pkg.version,
    onReady({ channel, remoteHandshake, peerPublicKey }) {
      if (generation !== bleLifecycleGeneration || worldNetwork !== network) {
        channel.close()
        return
      }
      try {
        router?.addRemoteRoute({
          omaId: remoteHandshake.connected_oma_id.toString('hex'),
          peerPublicKey,
          channel,
          publisher: remoteHandshake.publisher,
          openedAt: Date.now()
        })
        worldPeers++
        publishStatus()
      } catch {
        channel.close()
      }
    },
    onFrame({ frame, channel }) {
      if (generation === bleLifecycleGeneration && worldNetwork === network) {
        router?.receiveRemote(frame, channel)
      }
    },
    onChannelClose({ channel, remoteHandshake }) {
      if (generation === bleLifecycleGeneration && worldNetwork === network && remoteHandshake) {
        interactionCoordinator?.onRouteClosed(channel)
        router?.removeRemoteRoute(remoteHandshake.connected_oma_id.toString('hex'), channel)
        worldPeers = Math.max(0, worldPeers - 1)
        publishStatus()
      }
    },
    onError(error) {
      if (generation !== bleLifecycleGeneration || worldNetwork !== network) return
      send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
        text: `world network error: ${boundedDetail(error.message)}`
      })
    }
  })
  worldNetwork = network
  try {
    await network.start(localOmaId)
    if (generation !== bleLifecycleGeneration || worldNetwork !== network || shutdownRequested) {
      await network.destroy()
      return
    }
    worldState = 'online'
    publishStatus()
  } catch (error) {
    if (generation !== bleLifecycleGeneration || shutdownRequested) return
    await disconnectBle()
    throw error
  }
}

async function disconnectBle() {
  bleState = 'reconnecting'
  worldState = 'stopping'
  publishStatus()
  const oldNetwork = worldNetwork
  router?.close()
  await interactionCoordinator?.disconnectBle()
  router = null
  worldNetwork = null
  if (oldNetwork) await oldNetwork.destroy()
  bleDelivery?.disconnect()
  const oldWorldLog = worldLog
  worldLog = null
  if (oldWorldLog) await oldWorldLog.close()
  if (routes && localRouteOwner) routes.removeLocal(localRouteOwner)
  bleDelivery = null
  publisherWorldDelivery = null
  interactionCoordinator = null
  routes = null
  localRouteOwner = null
  connectedOmaId = null
  worldPeers = 0
  worldState = 'offline'
  publishStatus()
}

function publishStatus() {
  if (canonicalWorldKey === null) return
  statusView.publish({
    role: config.role,
    worldKey: canonicalWorldKey,
    selectedOma: config.oma || 'automatic',
    connectedOma: connectedOmaId || 'none',
    ble: bleState,
    updater: updaterState,
    world: worldState,
    worldPeers,
    pendingInteractions: interactionCoordinator?.getPendingCount() || 0,
    version: pkg.version
  })
}

function close({ preservePipe = false } = {}) {
  if (closePromise) return closePromise
  closePromise = (async () => {
    let firstError = null
    const attempt = async (operation) => {
      try {
        await operation()
      } catch (error) {
        if (firstError === null) firstError = error
      }
    }

    ++bleLifecycleGeneration
    await attempt(() => bleLifecycleTail)
    if (router) router.close()
    if (interactionCoordinator) await attempt(() => interactionCoordinator.shutdown())
    interactionCoordinator = null
    router = null
    if (worldNetwork) await attempt(() => worldNetwork.destroy())
    worldNetwork = null
    if (bleDelivery) bleDelivery.destroy()
    bleDelivery = null
    publisherWorldDelivery = null
    for (const pending of pendingBleWrites.values()) {
      pending.resolve({ ok: false, error: 'worker shutdown' })
    }
    pendingBleWrites.clear()
    if (worldLog) await attempt(() => worldLog.close())
    worldLog = null
    if (world) await attempt(() => world.close())
    if (pear) await attempt(() => pear.close())
    if (updaterSwarm) await attempt(() => updaterSwarm.destroy())
    if (updaterStore) await attempt(() => updaterStore.close())
    if (!preservePipe) pipe.destroy()
    if (firstError) throw firstError
  })()
  return closePromise
}

async function shutdownFromHost() {
  if (shutdownRequested) return
  shutdownRequested = true
  let exitCode = 0
  try {
    await close({ preservePipe: true })
  } catch (error) {
    exitCode = 1
    reportWorldError(error)
  }
  await sendFinalWorkerMessage(WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE, { exitCode })
}

async function sendFinalWorkerMessage(type, payload) {
  const message = encodeWorkerMessage(type, payload)
  const frame = Buffer.allocUnsafe(message.length + 2)
  frame.writeUInt16LE(message.length, 0)
  message.copy(frame, 2)
  Bare.IPC.write(frame)
  await new Promise((resolve) => setImmediate(resolve))
}

function withTimeout(promise, milliseconds, onLateResolve) {
  return new Promise((resolve, reject) => {
    let timedOut = false
    const timer = setTimeout(() => {
      timedOut = true
      const error = new Error('Storage did not open within 5000 ms')
      error.code = 'STORAGE_OPEN_TIMEOUT'
      reject(error)
    }, milliseconds)
    promise.then(
      (value) => {
        clearTimeout(timer)
        if (timedOut) {
          Promise.resolve(onLateResolve(value)).catch(() => {})
          return
        }
        resolve(value)
      },
      (error) => {
        clearTimeout(timer)
        reject(error)
      }
    )
  })
}

function startupErrorCode(error) {
  if (error?.code === 'STORAGE_OPEN_TIMEOUT') return error.code
  if (error?.message?.includes('File descriptor could not be locked')) return 'STORAGE_IN_USE'
  return 'STORAGE_OPEN_FAILED'
}

function boundedDetail(detail) {
  const bytes = Buffer.from(detail)
  if (bytes.length <= 128) return detail
  return bytes
    .subarray(0, 128)
    .toString()
    .replace(/\ufffd+$/, '')
}

function sendBleFrame(frame) {
  const allocated = allocateBleOperationId(nextBleOperationId, pendingBleWrites)
  nextBleOperationId = allocated.nextOperationId
  return new Promise((resolve) => {
    pendingBleWrites.set(allocated.operationId, { resolve })
    send(WORKER_MESSAGE_TYPES.BLE_SEND, { operationId: allocated.operationId, frame })
  })
}

function onBleWriteResult(result) {
  const pending = pendingBleWrites.get(result.operationId)
  if (!pending) {
    send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
      text: `stale BLE write result: ${result.operationId}`
    })
    return
  }
  pendingBleWrites.delete(result.operationId)
  pending.resolve(result.ok ? { ok: true } : { ok: false, error: result.error })
}

function reportWorldError(error) {
  send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
    text: `world log error: ${boundedDetail(error.message)}`
  })
}

function sendAndWait(type, payload = null) {
  if (pipe.destroyed) return Promise.resolve()
  pipe.write(encodeWorkerMessage(type, payload))
  return Writable.drained(pipe).then(() => undefined)
}

function send(type, payload = null) {
  if (!pipe.destroyed) pipe.write(encodeWorkerMessage(type, payload))
}
