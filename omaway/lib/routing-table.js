const { CAPACITIES, ERROR_CODES } = require('./protocol-constants')

const OMA_ID_PATTERN = /^[0-9a-f]{32}$/

class RouteError extends Error {
  constructor(reason, wireCode = null) {
    super(reason)
    this.name = 'RouteError'
    this.reason = reason
    this.wireCode = wireCode
  }
}

class RoutingTable {
  constructor() {
    this.local = null
    this.remotes = new Map()
  }

  setLocal(omaId, channel) {
    requireOmaId(omaId)
    if (this.local !== null) throw new RouteError('LOCAL_ROUTE_ACTIVE')
    this.local = Object.freeze({ omaId, channel })
    return this.local
  }

  removeLocal(channel) {
    if (this.local === null || this.local.channel !== channel) return null
    const removed = this.local
    this.local = null
    return removed
  }

  addRemote(route) {
    requireRemoteRoute(route)
    if (this.remotes.has(route.omaId)) throw new RouteError('ROUTE_OWNERSHIP_CONFLICT')
    for (const active of this.remotes.values()) {
      if (active.channel === route.channel) throw new RouteError('CHANNEL_ROUTE_ACTIVE')
    }
    if (this.remotes.size >= CAPACITIES.MAX_PEERS) throw new RouteError('ROUTE_TABLE_FULL')
    const stored = Object.freeze({
      omaId: route.omaId,
      peerPublicKey: Buffer.from(route.peerPublicKey),
      channel: route.channel,
      publisher: route.publisher,
      openedAt: route.openedAt
    })
    this.remotes.set(stored.omaId, stored)
    return stored
  }

  removeRemote(omaId, channel) {
    const route = this.remotes.get(omaId)
    if (route === undefined || route.channel !== channel) return null
    this.remotes.delete(omaId)
    return route
  }

  resolve(omaId) {
    requireOmaId(omaId)
    if (this.local !== null && this.local.omaId === omaId) {
      return { kind: 'local', route: this.local }
    }
    const route = this.remotes.get(omaId)
    if (route !== undefined) return { kind: 'remote', route }
    throw new RouteError('DESTINATION_UNAVAILABLE', ERROR_CODES.DESTINATION_UNAVAILABLE)
  }

  listPeers() {
    return Array.from(this.remotes.values()).slice(0, CAPACITIES.MAX_PEERS)
  }
}

function requireOppositePeerRoles(localPublisher, remotePublisher) {
  if (typeof localPublisher !== 'boolean' || typeof remotePublisher !== 'boolean') {
    throw new RouteError('INVALID_ROLE')
  }
  if (localPublisher === remotePublisher) throw new RouteError('ROLE_CONFLICT')
  return { localPublisher, remotePublisher }
}

function requireOmaId(omaId) {
  if (!OMA_ID_PATTERN.test(omaId) || omaId === '0'.repeat(32)) {
    throw new RouteError('INVALID_OMA_ID')
  }
}

function requireRemoteRoute(route) {
  if (route === null || typeof route !== 'object') throw new RouteError('INVALID_ROUTE')
  requireOmaId(route.omaId)
  if (!Buffer.isBuffer(route.peerPublicKey) || route.peerPublicKey.length !== 32) {
    throw new RouteError('INVALID_PEER_PUBLIC_KEY')
  }
  if (route.channel === null || typeof route.channel !== 'object') {
    throw new RouteError('INVALID_CHANNEL')
  }
  if (typeof route.publisher !== 'boolean') throw new RouteError('INVALID_ROLE')
  if (!Number.isFinite(route.openedAt)) throw new RouteError('INVALID_OPENED_TIME')
}

module.exports = { RouteError, RoutingTable, requireOppositePeerRoles }
