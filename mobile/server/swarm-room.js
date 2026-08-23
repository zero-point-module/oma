import { createHash } from 'node:crypto'

import compactEncoding from 'compact-encoding'
import Hyperswarm from 'hyperswarm'
import Protomux from 'protomux'

import constants from '../../omaway/lib/protocol-constants.js'

const { PROTOCOL_VERSION, PROTOMUX } = constants
const OMA_ID_PATTERN = /^[0-9a-f]{32}$/
const WORLD_KEY_PATTERN = /^[0-9a-f]{64}$/
const OMA_ID_ENCODING = compactEncoding.fixed(16)

export const OMAWAY_HANDSHAKE = {
  preencode(state, value) {
    compactEncoding.uint.preencode(state, value.protocolVersion)
    compactEncoding.fixed32.preencode(state, value.worldKey)
    OMA_ID_ENCODING.preencode(state, value.connectedOmaId)
    compactEncoding.string.preencode(state, value.omawayVersion)
    compactEncoding.bool.preencode(state, value.publisher)
  },
  encode(state, value) {
    compactEncoding.uint.encode(state, value.protocolVersion)
    compactEncoding.fixed32.encode(state, value.worldKey)
    OMA_ID_ENCODING.encode(state, value.connectedOmaId)
    compactEncoding.string.encode(state, value.omawayVersion)
    compactEncoding.bool.encode(state, value.publisher)
  },
  decode(state) {
    return {
      protocolVersion: compactEncoding.uint.decode(state),
      worldKey: Buffer.from(compactEncoding.fixed32.decode(state)),
      connectedOmaId: Buffer.from(OMA_ID_ENCODING.decode(state)),
      omawayVersion: compactEncoding.string.decode(state),
      publisher: compactEncoding.bool.decode(state)
    }
  }
}

export function deriveWorldKey(value) {
  if (WORLD_KEY_PATTERN.test(value || '')) return Buffer.from(value, 'hex')
  return createHash('sha256').update(String(value || 'oma-demo')).digest()
}

export class SwarmRoom {
  constructor({
    hub,
    connectedOmaId,
    world = 'oma-demo',
    createSwarm = () => new Hyperswarm(),
    onFrame = (frame, peer) => hub.receiveSwarmFrame(frame, peer),
    onRoutesChanged = () => {},
    log = console.log
  }) {
    if (!OMA_ID_PATTERN.test(connectedOmaId || '') || /^0+$/.test(connectedOmaId)) {
      throw new Error('invalid connected OMA id')
    }
    this.hub = hub
    this.connectedOmaId = connectedOmaId
    this.worldKey = deriveWorldKey(world)
    this.createSwarm = createSwarm
    this.onFrame = onFrame
    this.onRoutesChanged = onRoutesChanged
    this.log = log
    this.swarm = null
    this.discovery = null
    this.channels = new Set()
  }

  async open() {
    if (this.swarm) return
    this.swarm = this.createSwarm()
    this.swarm.on('connection', (socket) => this._attach(socket))
    this.discovery = this.swarm.join(this.worldKey, { server: true, client: true })
    await this.discovery.flushed()
  }

  async close() {
    for (const channel of this.channels) channel.close()
    this.channels.clear()
    if (this.swarm) await this.swarm.destroy()
    this.discovery = null
    this.swarm = null
  }

  _attach(socket) {
    const mux = Protomux.from(socket)
    let message
    let peer = null
    const channel = mux.createChannel({
      protocol: PROTOMUX.PROTOCOL,
      handshake: OMAWAY_HANDSHAKE,
      onopen: (remoteHandshake) => {
        this._validateHandshake(remoteHandshake)
        peer = {
          localOmaId: this.connectedOmaId,
          remoteOmaId: remoteHandshake.connectedOmaId.toString('hex'),
          send: (frame) => message.send(Buffer.from(frame))
        }
        this.channels.add(channel)
        this.hub.addSwarmPeer(peer)
        this.onRoutesChanged()
        this.log(`[swarm] Oma peer connected ${peer.remoteOmaId.slice(-6)}`)
      },
      onclose: () => {
        this.channels.delete(channel)
        if (peer) this.hub.removeSwarmPeer(peer)
        this.onRoutesChanged()
      }
    })
    if (!channel) return
    message = channel.addMessage({
      encoding: compactEncoding.buffer,
      onmessage: (frame) => {
        try {
          this.onFrame(Buffer.from(frame), peer)
        } catch (error) {
          this.log(`[swarm] rejected frame: ${error.message}`)
        }
      }
    })
    channel.open({
      protocolVersion: PROTOCOL_VERSION,
      worldKey: this.worldKey,
      connectedOmaId: Buffer.from(this.connectedOmaId, 'hex'),
      omawayVersion: 'oma-mobile/0.1.0',
      publisher: false
    })
  }

  _validateHandshake(handshake) {
    if (handshake.protocolVersion !== PROTOCOL_VERSION) throw new Error('wrong protocol version')
    if (!handshake.worldKey.equals(this.worldKey)) throw new Error('different world key')
    if (/^0+$/.test(handshake.connectedOmaId.toString('hex'))) throw new Error('zero connected OMA id')
    if (handshake.connectedOmaId.toString('hex') === this.connectedOmaId) {
      throw new Error('duplicate connected OMA id')
    }
    if (Buffer.byteLength(handshake.omawayVersion, 'utf8') > 32) {
      throw new Error('Omaway version is too long')
    }
  }
}