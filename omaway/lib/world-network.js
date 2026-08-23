const Hyperswarm = require('hyperswarm')
const Protomux = require('protomux')
const { createPearChannel, PROTOCOL } = require('./pear-channel')

class WorldNetwork {
  constructor({
    world,
    role,
    bootstrap,
    omawayVersion,
    createSwarm = (options) => new Hyperswarm(options),
    onConnection = () => {},
    onError = () => {},
    onFrame = () => {},
    onReady = () => {},
    onChannelClose = () => {}
  }) {
    if (!world?.store || !Buffer.isBuffer(world.key) || !Buffer.isBuffer(world.discoveryKey)) {
      throw new Error('World store is invalid')
    }
    if (role !== 'publisher' && role !== 'reader') {
      throw new Error('Role must be publisher or reader')
    }
    if (bootstrap !== undefined) {
      if (!Array.isArray(bootstrap) || bootstrap.length === 0 || bootstrap.length > 16) {
        throw new Error('World bootstrap must contain 1 through 16 loopback addresses')
      }
      for (const address of bootstrap) {
        if (
          !address ||
          (address.host !== '127.0.0.1' && address.host !== '::1') ||
          !Number.isInteger(address.port) ||
          address.port < 1 ||
          address.port > 65535
        ) {
          throw new Error('World bootstrap must contain only valid loopback addresses')
        }
      }
    }
    this.world = world
    this.role = role
    this.bootstrap = bootstrap?.map(({ host, port }) => ({ host, port })) || null
    this.omawayVersion = omawayVersion
    this.createSwarm = createSwarm
    this.onConnection = onConnection
    this.onError = onError
    this.onFrame = onFrame
    this.onReady = onReady
    this.onChannelClose = onChannelClose
    this.swarm = null
    this.discovery = null
    this.channels = new Set()
    this.connections = new Set()
    this.startPromise = null
    this.destroyPromise = null
    this.localHandshake = null
    this.paired = new Map()
    this.channelMetadata = new Map()
  }

  start(localOmaId) {
    if (
      !Buffer.isBuffer(localOmaId) ||
      localOmaId.length !== 16 ||
      localOmaId.every((byte) => byte === 0)
    ) {
      return Promise.reject(new Error('Local Oma ID is invalid'))
    }
    if (this.startPromise) return this.startPromise
    if (this.destroyPromise) return Promise.reject(new Error('World network is destroyed'))

    this.localHandshake = {
      protocol_version: 1,
      world_key: this.world.key,
      connected_oma_id: Buffer.from(localOmaId),
      omaway_version: this.omawayVersion,
      publisher: this.role === 'publisher'
    }
    this.swarm = this.createSwarm(this.bootstrap === null ? {} : { bootstrap: this.bootstrap })
    this.swarm.on('connection', (connection, peerInfo) => this._onConnection(connection, peerInfo))
    this.discovery = this.swarm.join(this.world.discoveryKey, {
      server: this.role === 'publisher',
      client: this.role === 'reader'
    })
    this.startPromise = Promise.resolve(this.discovery.flushed())
    return this.startPromise
  }

  _onConnection(connection, peerInfo) {
    this.connections.add(connection)
    connection.on('error', (error) => this.onError(error, connection))
    connection.once('close', () => this.connections.delete(connection))
    this.world.store.replicate(connection)
    const mux = Protomux.from(connection)
    this.onConnection(connection, peerInfo, mux)

    const peerPublicKey = Buffer.isBuffer(peerInfo?.publicKey)
      ? Buffer.from(peerInfo.publicKey)
      : Buffer.isBuffer(connection.remotePublicKey)
        ? Buffer.from(connection.remotePublicKey)
        : null
    const open = () => {
      const channel = createPearChannel({
        mux,
        localHandshake: this.localHandshake,
        worldKey: this.world.key,
        onFrame: (frame, receivedChannel) => {
          const metadata = this.channelMetadata.get(receivedChannel)
          if (!metadata) return receivedChannel.close()
          const event = { frame, ...metadata }
          if (this.onFrame.length >= 2) this.onFrame(frame, receivedChannel, connection, mux)
          else this.onFrame(event)
        },
        onReady: (readyChannel, remoteHandshake) => {
          if (!peerPublicKey || peerPublicKey.length !== 32) {
            readyChannel.close()
            return
          }
          const metadata = {
            channel: readyChannel,
            remoteHandshake,
            connection,
            mux,
            peerPublicKey: Buffer.from(peerPublicKey)
          }
          this.channelMetadata.set(readyChannel, metadata)
          if (this.onReady.length >= 2) {
            this.onReady(readyChannel, remoteHandshake, connection, mux, metadata.peerPublicKey)
          } else this.onReady(metadata)
        },
        onError: (error, failedChannel) => this.onError(error, connection, failedChannel),
        onChannelClose: (closedChannel) => {
          this.channels.delete(closedChannel)
          const metadata = this.channelMetadata.get(closedChannel) || {
            channel: closedChannel,
            remoteHandshake: null,
            connection,
            mux,
            peerPublicKey: peerPublicKey && Buffer.from(peerPublicKey)
          }
          this.channelMetadata.delete(closedChannel)
          if (this.onChannelClose.length >= 2) this.onChannelClose(closedChannel, connection, mux)
          else this.onChannelClose(metadata)
        }
      })
      if (channel === null) {
        connection.destroy(
          new Error(`Cannot ${this.role === 'publisher' ? 'accept' : 'open'} oma/1`)
        )
        return null
      }
      this.channels.add(channel)
      channel.open(this.localHandshake)
      return channel
    }

    if (this.role === 'publisher') {
      const pair = () => open()
      mux.pair({ protocol: PROTOCOL }, pair)
      this.paired.set(mux, pair)
    } else {
      open()
    }
  }

  destroy() {
    if (this.destroyPromise) return this.destroyPromise
    this.destroyPromise = (async () => {
      for (const [mux, pair] of this.paired) mux.unpair({ protocol: PROTOCOL }, pair)
      this.paired.clear()
      const channels = Array.from(this.channels)
      for (const channel of channels) channel.close()
      await Promise.allSettled(channels.map((channel) => channel.fullyClosed()))
      await this.discovery?.destroy()
      await this.swarm?.destroy()
      this.channels.clear()
      this.connections.clear()
      this.channelMetadata.clear()
    })()
    return this.destroyPromise
  }
}

module.exports = { WorldNetwork }
