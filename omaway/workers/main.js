const PearRuntime = require('pear-runtime')
const Hyperswarm = require('hyperswarm')
const Corestore = require('corestore')
const goodbye = require('graceful-goodbye')
const FramedStream = require('framed-stream')
const path = require('bare-path')
const dir = require('bare-storage')
const { isBareKit } = require('which-runtime')
const { HOST_MESSAGE_TYPES, decodeHostMessage } = require('../lib/host-protocol')
const { WORKER_MESSAGE_TYPES, encodeWorkerMessage } = require('../lib/worker-protocol')

const argv = (index) => Bare.argv[index + (isBareKit ? 0 : 2)]
const updaterConfig = {
  updates: argv(0) !== 'false',
  version: argv(1),
  upgrade: argv(2),
  name: argv(3),
  dir: argv(4) || dir.persistent(),
  app: argv(5)
}

const pipe = new FramedStream(Bare.IPC, { bits: 16 })
const store = new Corestore(path.join(updaterConfig.dir, 'pear-runtime', 'corestore'))
const swarm = new Hyperswarm()
const pear = new PearRuntime({ ...updaterConfig, swarm, store })
let connectedOmaId = null

pear.updater.on('error', console.error)
if (updaterConfig.updates !== false) {
  swarm.on('connection', (connection) => store.replicate(connection))
  swarm.join(pear.updater.drive.core.discoveryKey, {
    client: true,
    server: false
  })
}

console.log('Application storage:', pear.storage)

pear.updater.on('updating', () => send(WORKER_MESSAGE_TYPES.PEAR_UPDATING))
pear.updater.on('updated', () => send(WORKER_MESSAGE_TYPES.PEAR_UPDATED))

goodbye(async () => {
  await swarm.destroy()
  await pear.close()
  await store.close()
})

pipe.on('data', (data) => {
  onmessage(data).catch((error) => {
    send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
      text: `worker message failed: ${error.message}`
    })
  })
})

send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, { text: 'hello from worker' })

async function onmessage(data) {
  let message

  try {
    message = decodeHostMessage(data)
  } catch (error) {
    send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
      text: `rejected host message: ${error.code}`
    })
    return
  }

  switch (message.type) {
    case HOST_MESSAGE_TYPES.APPLY_UPDATE:
      await pear.ready()
      await pear.updater.applyUpdate()
      send(WORKER_MESSAGE_TYPES.PEAR_UPDATE_APPLIED)
      return

    case HOST_MESSAGE_TYPES.BLE_CONNECTED:
      connectedOmaId = message.payload.omaId
      send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
        text: `ble connected: ${connectedOmaId}`
      })
      return

    case HOST_MESSAGE_TYPES.BLE_DISCONNECTED:
      if (connectedOmaId === message.payload.omaId) connectedOmaId = null
      send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
        text: `ble disconnected: ${message.payload.omaId}`
      })
      return

    case HOST_MESSAGE_TYPES.OMA_EVENT: {
      const sourceOmaId = message.payload.frame.subarray(13, 29).toString('hex')
      if (sourceOmaId !== connectedOmaId) {
        send(WORKER_MESSAGE_TYPES.WORKER_MESSAGE, {
          text: `rejected oma event source: ${sourceOmaId}`
        })
        return
      }

      send(WORKER_MESSAGE_TYPES.ROUTE_RESULT, {
        frame: message.payload.frame
      })
    }
  }
}

function send(type, payload = null) {
  pipe.write(encodeWorkerMessage(type, payload))
}
