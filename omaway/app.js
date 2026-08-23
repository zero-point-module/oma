const FramedStream = require('framed-stream')
const PearRuntime = require('pear-runtime')
const ReadyResource = require('ready-resource')
const { HOST_MESSAGE_TYPES, encodeHostMessage } = require('./lib/host-protocol')
const { WORKER_MESSAGE_TYPES, decodeWorkerMessage } = require('./lib/worker-protocol')

module.exports = class App extends ReadyResource {
  constructor({ dir, app, updates, version, upgrade, name, createBleLink = null }) {
    super()

    this.dir = dir
    this.app = app
    this.updates = updates
    this.version = version
    this.upgrade = upgrade
    this.name = name
    this.createBleLink = createBleLink

    this.IPC = null
    this.pipe = null
    this.bleLink = null
  }

  _open() {
    this.IPC = PearRuntime.run(require.resolve('./workers/main.js'), [
      String(this.updates),
      this.version,
      this.upgrade,
      this.name,
      this.dir,
      this.app || ''
    ])
    this.pipe = new FramedStream(this.IPC, { bits: 16 })

    this.pipe.on('data', (data) => this._onmessage(data))
    this.pipe.on('error', (err) => this.emit('error', err))
    this.IPC.on('error', (err) => this.emit('error', err))
    this.IPC.on('exit', (code) => {
      if (code === 0 || this.closing !== null || this.closed) return
      this.emit('error', new Error(`Updates worker exited with code ${code}`))
    })

    if (this.createBleLink) {
      this.bleLink = this.createBleLink({
        onState: (state) => this._onBleState(state),
        onEvent: (data) => {
          const frame = Buffer.from(data)
          this.emit('ble-event', frame)
          this.forwardOmaEvent(frame)
        },
        onError: (error) => this.emit('error', error)
      })
      this.bleLink.start()
    }
  }

  _close() {
    const pipe = this.pipe
    const IPC = this.IPC
    const bleLink = this.bleLink

    this.pipe = null
    this.IPC = null
    this.bleLink = null

    bleLink?.destroy()
    pipe?.destroy()
    IPC?.destroy()
  }

  _onBleState(state) {
    this.emit('ble-state', state)

    if (state.state === 'connected' && state.omaId) {
      this.bleConnected(state.omaId)
    } else if ((state.state === 'disconnected' || state.state === 'error') && state.omaId) {
      this.bleDisconnected(state.omaId)
    }
  }

  _onmessage(data) {
    let message

    try {
      message = decodeWorkerMessage(data)
    } catch (error) {
      this.emit('error', error)
      return
    }

    switch (message.type) {
      case WORKER_MESSAGE_TYPES.PEAR_UPDATING:
        this.emit('updating')
        return

      case WORKER_MESSAGE_TYPES.PEAR_UPDATED:
        this.emit('updated')
        this._send(encodeHostMessage(HOST_MESSAGE_TYPES.APPLY_UPDATE))
        return

      case WORKER_MESSAGE_TYPES.PEAR_UPDATE_APPLIED:
        this.emit('update-applied')
        return

      case WORKER_MESSAGE_TYPES.ROUTE_RESULT:
        this.emit('route-result', message.payload.frame)
        return

      case WORKER_MESSAGE_TYPES.WORKER_MESSAGE:
        this.emit('message', message.payload.text)
    }
  }

  _send(message) {
    if (this.pipe === null) return
    this.pipe.write(message)
  }

  bleConnected(omaId) {
    this._send(encodeHostMessage(HOST_MESSAGE_TYPES.BLE_CONNECTED, { omaId }))
  }

  bleDisconnected(omaId) {
    this._send(encodeHostMessage(HOST_MESSAGE_TYPES.BLE_DISCONNECTED, { omaId }))
  }

  forwardOmaEvent(frame) {
    this._send(encodeHostMessage(HOST_MESSAGE_TYPES.OMA_EVENT, { frame }))
  }

  async exit(code = 0) {
    Bare.exitCode = code
    await this.close()
  }
}
