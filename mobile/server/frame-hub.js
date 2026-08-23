import { Buffer } from 'buffer'

import { decodeOmaFrame } from '../src/oma-protocol.js'

const OMA_ID_PATTERN = /^[0-9a-f]{32}$/

export class FrameHub {
  constructor() {
    this.clients = new Map()
    this.swarmPeers = new Set()
  }

  addClient(client, omaId, profile = {}) {
    if (!OMA_ID_PATTERN.test(omaId) || /^0+$/.test(omaId)) {
      throw new Error('invalid mobile OMA id')
    }
    this.clients.set(client, {
      omaId,
      name: cleanText(profile.name, 'Oma'),
      avatar: profile.avatar === 'tex' ? 'tex' : 'merle',
      device: profile.device === 'computer' ? 'computer' : 'phone'
    })
  }

  removeClient(client) {
    this.clients.delete(client)
  }

  clientEntries() {
    return this.clients.entries()
  }

  peersFor(client) {
    const localProfile = this.clients.get(client)
    if (!localProfile) return []
    const peers = new Map()
    for (const [candidate, profile] of this.clients) {
      if (candidate !== client) peers.set(profile.omaId, { ...profile, presence: 1 })
    }
    for (const peer of this.swarmPeers) {
      if (peer.localOmaId !== localProfile.omaId || peers.has(peer.remoteOmaId)) continue
      peers.set(peer.remoteOmaId, remoteProfile(peer.remoteOmaId))
    }
    return [...peers.values()]
  }

  addSwarmPeer(peer) {
    this.swarmPeers.add(peer)
  }

  removeSwarmPeer(peer) {
    this.swarmPeers.delete(peer)
  }

  receiveClientFrame(client, bytes) {
    const boundProfile = this.clients.get(client)
    if (!boundProfile) throw new Error('mobile session is not registered')

    const frame = Buffer.from(bytes)
    const decoded = decodeOmaFrame(frame)
    if (decoded.sourceId.toString('hex') !== boundProfile.omaId) {
      throw new Error('frame source id does not match mobile session')
    }

    const destinationId = decoded.destinationId.toString('hex')
    let deliveredLocally = false
    for (const [destination, profile] of this.clients) {
      if (destination !== client && profile.omaId === destinationId) {
        destination.send(frame)
        deliveredLocally = true
      }
    }
    if (!deliveredLocally && !/^0+$/.test(destinationId)) {
      for (const peer of this.swarmPeers) {
        if (peer.localOmaId === boundProfile.omaId && peer.remoteOmaId === destinationId) peer.send(frame)
      }
    }
    return decoded
  }

  routeGatewayFrame(bytes, localOmaId) {
    const frame = Buffer.from(bytes)
    const decoded = decodeOmaFrame(frame)
    const destinationId = decoded.destinationId.toString('hex')
    let deliveredLocally = false
    for (const [client, profile] of this.clients) {
      if (profile.omaId === destinationId) {
        client.send(frame)
        deliveredLocally = true
      }
    }
    if (!deliveredLocally) {
      for (const peer of this.swarmPeers) {
        if (peer.localOmaId === localOmaId && peer.remoteOmaId === destinationId) peer.send(frame)
      }
    }
    return decoded
  }

  receiveSwarmFrame(bytes, peer = null) {
    const frame = Buffer.from(bytes)
    const decoded = decodeOmaFrame(frame)
    if (peer && decoded.sourceId.toString('hex') !== peer.remoteOmaId) {
      throw new Error('swarm frame source id does not match handshake')
    }
    const destinationId = decoded.destinationId.toString('hex')

    for (const [client, profile] of this.clients) {
      if (profile.omaId === destinationId) client.send(frame)
    }
    return decoded
  }
}

function cleanText(value, fallback) {
  return typeof value === 'string' && value.trim() ? value.trim().slice(0, 24) : fallback
}

function remoteProfile(omaId) {
  const suffix = omaId.slice(-6)
  return {
    omaId,
    presence: 1,
    name: `Oma ${suffix}`,
    avatar: Number.parseInt(omaId.slice(-1), 16) % 2 ? 'merle' : 'tex',
    device: 'remote'
  }
}
