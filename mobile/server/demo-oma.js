import { Buffer } from 'buffer'

import codec from '../../omaway/lib/protocol-codec.js'
import constants from '../../omaway/lib/protocol-constants.js'
import { decodeOmaFrame } from '../src/oma-protocol.js'

const { encodeFrame } = codec
const { ACK_STATUSES, FLAGS, INTERACTIONS, MESSAGE_TYPES, RESULTS } = constants

export const DEMO_OMA_ID = '74657800000000000000000000000001'

export class DemoOma {
  constructor({ fillRandom = (bytes) => globalThis.crypto.getRandomValues(bytes) } = {}) {
    this.fillRandom = fillRandom
  }

  receive(bytes) {
    const request = decodeOmaFrame(bytes)
    if (
      request.type !== MESSAGE_TYPES.INTERACTION_REQUEST ||
      request.destinationId.toString('hex') !== DEMO_OMA_ID ||
      request.payload.interactionType !== INTERACTIONS.GREET
    ) {
      return []
    }

    const sourceId = Buffer.from(DEMO_OMA_ID, 'hex')
    return [
      encodeFrame({
        version: 1,
        type: MESSAGE_TYPES.ACK,
        flags: FLAGS.RESPONSE,
        messageId: this._messageId(),
        sourceId,
        destinationId: request.sourceId,
        payload: {
          acknowledgedSourceId: request.sourceId,
          acknowledgedMessageId: request.messageId,
          status: ACK_STATUSES.APPLIED
        }
      }),
      encodeFrame({
        version: 1,
        type: MESSAGE_TYPES.INTERACTION_RESULT,
        flags: FLAGS.ACK_REQUIRED | FLAGS.RESPONSE,
        messageId: this._messageId(),
        sourceId,
        destinationId: request.sourceId,
        payload: {
          requestSourceId: request.sourceId,
          requestMessageId: request.messageId,
          result: RESULTS.ACCEPTED
        }
      })
    ]
  }

  _messageId() {
    const bytes = new Uint8Array(8)
    this.fillRandom(bytes)
    return Buffer.from(bytes)
  }
}
