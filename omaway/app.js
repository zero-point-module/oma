const FramedStream = require('framed-stream')
const PearRuntime = require('pear-runtime')
const ReadyResource = require('ready-resource')
const { Writable } = require('streamx')
const { HOST_MESSAGE_TYPES, encodeHostMessage } = require('./lib/host-protocol')
const { WORKER_MESSAGE_TYPES, decodeWorkerMessage } = require('./lib/worker-protocol')
const { encodeWorkerConfig } = require('./lib/worker-config')

function boundedBleError(error) {
  const detail = error?.message || String(error || 'oma BLE write failed')
  const bytes = Buffer.from(detail)
  if (bytes.length <= 64 && bytes.length > 0) return detail
  const bounded = bytes
    .subarray(0, 64)
    .toString()
    .replace(/\ufffd+$/, '')
  return bounded || 'oma BLE write failed'
}

module.exports = class App extends ReadyResource {
  constructor({ dir, config, app, updates, version, upgrade, name, createBleLink = null }) {
    super()

    this.dir = dir
    this.config = config || { role: 'publisher', world: null, storage: dir, updates }
    this.workerConfig = {
      role: this.config.role,
      world: this.config.world,
      storage: this.config.storage,
      updates: this.config.updates,
      oma: this.config.oma || null,
      ...(this.config.bootstrap === undefined ? {} : { bootstrap: this.config.bootstrap })
    }
    this.expectedOmaId = this.config.oma || null
    this.app = app
    this.updates = updates
    this.version = version
    this.upgrade = upgrade
    this.name = name
    this.createBleLink = createBleLink

    this.IPC = null
    this.pipe = null
    this.bleLink = null
    this.activeBleWrites = new Map()
    this.acceptBleWrites = true
    this._workerShutdownPromise = null
    this._workerShutdownResolve = null
    this._workerExitPromise = null
    this._workerExitResolve = null
    this._workerExitCode = null
    this._workerExitReported = false
  }

  _open() {
    this.IPC = PearRuntime.run(require.resolve('./workers/main.js'), [
      encodeWorkerConfig(this.workerConfig),
      this.version,
      this.upgrade,
      this.name,
      this.app || ''
    ])
    this.pipe = new FramedStream(this.IPC, { bits: 16 })
    this._workerShutdownPromise = new Promise((resolve) => {
      this._workerShutdownResolve = resolve
    })
    this._workerExitPromise = new Promise((resolve) => {
      this._workerExitResolve = resolve
    })

    this.pipe.on('data', (data) => this._onmessage(data))
    this.pipe.on('error', (err) => this.emit('error', err))
    this.IPC.on('error', (err) => this.emit('error', err))
    this.IPC.once('close', () => {
      if (this._workerExitCode !== null) {
        this._workerExitResolve?.(this._workerExitCode)
        this._workerExitResolve = null
        this._reportWorkerExit(this._workerExitCode)
      }
    })
    this.IPC.on('exit', (code) => {
      this._workerExitCode = code
      this._workerExitResolve?.(code)
      this._workerExitResolve = null
      this._reportWorkerExit(code)
      if (code === 0 || this.closing !== null || this.closed) return
      const error = new Error(`Updates worker exited with code ${code}`)
      if (this._startupReject) {
        this._startupReject(error)
        this._startupResolve = null
        this._startupReject = null
      } else {
        this.emit('error', error)
      }
    })

    return new Promise((resolve, reject) => {
      this._startupResolve = resolve
      this._startupReject = reject
      this._startupTimer = setTimeout(() => {
        const error = new Error('Storage did not open within 5000 ms')
        error.code = 'STORAGE_OPEN_TIMEOUT'
        this._startupReject?.(error)
        this._startupResolve = null
        this._startupReject = null
        this.IPC?.destroy()
      }, 5000)
    })
  }

  _startBle() {
    if (this.createBleLink && this.bleLink === null) {
      this.bleLink = this.createBleLink({
        expectedOmaId: this.expectedOmaId,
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

  async _close() {
    this.acceptBleWrites = false
    const pipe = this.pipe
    const IPC = this.IPC
    const bleLink = this.bleLink

    bleLink?.destroy()
    await Promise.allSettled([...this.activeBleWrites.values()])

    let shutdownError = null
    if (pipe && IPC && !pipe.destroyed && !IPC.destroyed) {
      try {
        await this._sendAndWait(encodeHostMessage(HOST_MESSAGE_TYPES.SHUTDOWN))
        const acknowledgedCode = await withTimeout(
          this._workerShutdownPromise,
          5000,
          'worker shutdown acknowledgement timed out'
        )
        pipe.destroy()
        IPC.destroy()
        const exitCode = await withTimeout(this._workerExitPromise, 5000, 'worker exit timed out')
        if (acknowledgedCode !== exitCode) {
          throw new Error(`worker exit code mismatch: ${acknowledgedCode} != ${exitCode}`)
        }
        if (exitCode !== 0) throw new Error(`worker shutdown failed with code ${exitCode}`)
        this._reportWorkerExit(exitCode)
      } catch (error) {
        shutdownError = error
      }
    }

    this.pipe = null
    this.IPC = null
    this.bleLink = null
    pipe?.destroy()
    IPC?.destroy()
    if (this._startupTimer) clearTimeout(this._startupTimer)
    this._startupTimer = null
    this._startupReject?.(new Error('App closed before worker startup completed'))
    this._startupResolve = null
    this._startupReject = null
    this._workerShutdownResolve = null
    this._workerExitResolve = null
    if (shutdownError) throw shutdownError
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

      case WORKER_MESSAGE_TYPES.BLE_SEND:
        this._handleBleSend(message.payload)
        return

      case WORKER_MESSAGE_TYPES.WORLD_READY:
        this.emit('world-ready', message.payload)
        this._startBle()
        if (this._startupTimer) clearTimeout(this._startupTimer)
        this._startupTimer = null
        this._startupResolve?.()
        this._startupResolve = null
        this._startupReject = null
        return

      case WORKER_MESSAGE_TYPES.STARTUP_ERROR: {
        const error = new Error(message.payload.detail)
        error.code = message.payload.code
        if (this._startupTimer) clearTimeout(this._startupTimer)
        this._startupTimer = null
        this._startupReject?.(error)
        this._startupResolve = null
        this._startupReject = null
        this.IPC?.destroy()
        return
      }

      case WORKER_MESSAGE_TYPES.SHUTDOWN_COMPLETE:
        this._workerExitCode = message.payload.exitCode
        this._workerShutdownResolve?.(message.payload.exitCode)
        this._workerShutdownResolve = null
        return

      case WORKER_MESSAGE_TYPES.WORKER_MESSAGE:
        this.emit('message', message.payload.text)
        return

      case WORKER_MESSAGE_TYPES.STATUS:
        this.emit('status', message.payload)
    }
  }

  _send(message) {
    if (this.pipe === null) return
    this.pipe.write(message)
  }

  _sendAndWait(message) {
    if (this.pipe === null || this.pipe.destroyed) return Promise.resolve()
    this.pipe.write(message)
    return Writable.drained(this.pipe).then(() => undefined)
  }

  _handleBleSend({ operationId, frame }) {
    if (!this.acceptBleWrites || this.activeBleWrites.has(operationId)) return
    const operation = (async () => {
      let result
      try {
        if (!this.bleLink) throw new Error('oma BLE write failed')
        await this.bleLink.sendFrame(frame)
        result = { operationId, ok: true }
      } catch (error) {
        result = { operationId, ok: false, error: boundedBleError(error) }
      }
      await this._sendAndWait(encodeHostMessage(HOST_MESSAGE_TYPES.BLE_WRITE_RESULT, result))
    })().finally(() => this.activeBleWrites.delete(operationId))
    this.activeBleWrites.set(operationId, operation)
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

  moodBoost() {
    if (this.config.role !== 'publisher') {
      const error = new Error('mood-boost is available only to the publisher')
      error.code = 'PUBLISHER_ONLY'
      return Promise.reject(error)
    }
    return this._sendAndWait(encodeHostMessage(HOST_MESSAGE_TYPES.WORLD_MOOD_BOOST))
  }

  _reportWorkerExit(code) {
    if (this._workerExitReported) return
    this._workerExitReported = true
    this.emit('worker-exit', code)
  }

  async exit(code = 0) {
    Bare.exitCode = code
    await this.close()
  }
}

function withTimeout(promise, milliseconds, message) {
  if (!promise) return Promise.reject(new Error(message))
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error(message)), milliseconds)
    promise.then(
      (value) => {
        clearTimeout(timer)
        resolve(value)
      },
      (error) => {
        clearTimeout(timer)
        reject(error)
      }
    )
  })
}
