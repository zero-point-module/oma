const { ERROR_CODES, MESSAGE_TYPES } = require('./protocol-constants')

const GATEWAY_ID = Buffer.alloc(16)

class FramePolicyError extends Error {
  constructor(reason, wireCode) {
    super(reason)
    this.name = 'FramePolicyError'
    this.reason = reason
    this.wireCode = wireCode
  }
}

function authorizeLocalFrame(frame, context) {
  requireId(frame.sourceId, context.localOmaId, 'INVALID_SOURCE')

  switch (frame.type) {
    case MESSAGE_TYPES.INTERACTION_REQUEST: {
      let resolved
      try {
        resolved = context.routes?.resolve(frame.destinationId.toString('hex'))
      } catch {
        fail('DESTINATION_UNAVAILABLE')
      }
      if (resolved?.kind !== 'remote') fail('DESTINATION_UNAVAILABLE')
      return { type: 'SEND_REMOTE', route: resolved.route }
    }

    case MESSAGE_TYPES.INTERACTION_DECISION:
      requireId(frame.destinationId, GATEWAY_ID, 'INVALID_DESTINATION')
      return { type: 'HANDLE_LOCAL_DECISION' }

    case MESSAGE_TYPES.ACK:
    case MESSAGE_TYPES.ERROR: {
      const delivery = context.matchLocalDelivery?.(frame)
      if (delivery === null || delivery === undefined) fail('INVALID_STATE')
      return { type: 'RESOLVE_LOCAL_DELIVERY', delivery }
    }

    default:
      fail('INVALID_STATE')
  }
}

function authorizeRemoteFrame(frame, context) {
  switch (frame.type) {
    case MESSAGE_TYPES.INTERACTION_REQUEST:
    case MESSAGE_TYPES.INTERACTION_RESULT:
      requireId(frame.sourceId, context.remoteOmaId, 'INVALID_SOURCE')
      requireId(frame.destinationId, context.localOmaId, 'INVALID_DESTINATION')
      return { type: 'SEND_LOCAL_BLE' }

    case MESSAGE_TYPES.WORLD_EVENT:
      requireId(frame.sourceId, GATEWAY_ID, 'INVALID_SOURCE')
      requireId(frame.destinationId, GATEWAY_ID, 'INVALID_DESTINATION')
      if (
        context.remoteRoute === null ||
        context.remoteRoute === undefined ||
        context.remoteRoute.publisher !== true ||
        context.remoteRoute.channel !== context.channel ||
        !Buffer.isBuffer(context.remoteOmaId) ||
        context.remoteRoute.omaId !== context.remoteOmaId.toString('hex')
      ) {
        fail('INVALID_STATE')
      }
      return { type: 'SEND_LOCAL_BLE' }

    case MESSAGE_TYPES.ACK:
    case MESSAGE_TYPES.ERROR: {
      const send = context.matchRemoteSend?.(frame, context.channel)
      if (send === null || send === undefined) fail('INVALID_STATE')
      return { type: 'RESOLVE_REMOTE_SEND', send }
    }

    default:
      fail('INVALID_STATE')
  }
}

function authorizeBleOutput(frame, context) {
  let permitted = false
  switch (frame.type) {
    case MESSAGE_TYPES.HELLO:
    case MESSAGE_TYPES.PEER_LIST:
      permitted =
        sameId(frame.sourceId, GATEWAY_ID) && sameId(frame.destinationId, context.localOmaId)
      break

    case MESSAGE_TYPES.INTERACTION_REQUEST:
    case MESSAGE_TYPES.INTERACTION_RESULT:
      permitted =
        !sameId(frame.sourceId, GATEWAY_ID) &&
        !sameId(frame.sourceId, context.localOmaId) &&
        sameId(frame.destinationId, context.localOmaId)
      break

    case MESSAGE_TYPES.WORLD_EVENT:
      permitted = sameId(frame.sourceId, GATEWAY_ID) && sameId(frame.destinationId, GATEWAY_ID)
      break

    case MESSAGE_TYPES.ACK:
    case MESSAGE_TYPES.ERROR:
      permitted =
        sameId(frame.sourceId, GATEWAY_ID) && sameId(frame.destinationId, context.localOmaId)
      break
  }

  if (!permitted) fail('INVALID_STATE')
  return { type: 'SEND_LOCAL_BLE' }
}

function requireId(actual, expected, reason) {
  if (!sameId(actual, expected)) fail(reason)
}

function sameId(left, right) {
  return Buffer.isBuffer(left) && Buffer.isBuffer(right) && left.length === 16 && left.equals(right)
}

function fail(reason) {
  throw new FramePolicyError(reason, ERROR_CODES[reason])
}

module.exports = {
  FramePolicyError,
  authorizeBleOutput,
  authorizeLocalFrame,
  authorizeRemoteFrame
}
