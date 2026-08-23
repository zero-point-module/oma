import {
  createGreetFrame,
  createInteractionDecisionFrame,
  decodeOmaFrame,
  randomMessageId
} from './oma-protocol.js'

const RESULT_STATES = ['rejected', 'accepted', 'timeout', 'unavailable', 'failed']

export class OmaSession {
  constructor({
    omaId,
    name = 'Oma',
    avatar = 'merle',
    device = 'browser',
    createSocket = (url) => new WebSocket(url),
    fillRandom = (bytes) => globalThis.crypto.getRandomValues(bytes),
    onChange = () => {}
  }) {
    this.omaId = omaId
    this.profile = { name, avatar, device }
    this.createSocket = createSocket
    this.fillRandom = fillRandom
    this.onChange = onChange
    this.socket = null
    this.state = {
      connection: 'idle',
      peers: [],
      interaction: null,
      incoming: null,
      error: null
    }
  }

  connect(url) {
    this.state.connection = 'connecting'
    this._notify()
    this.socket = this.createSocket(url)
    this.socket.binaryType = 'arraybuffer'
    this.socket.addEventListener('open', () => {
      this.socket.send(JSON.stringify({ type: 'register', omaId: this.omaId, ...this.profile }))
    })
    this.socket.addEventListener('message', (event) => this._onMessage(event.data))
    this.socket.addEventListener('close', () => {
      this.state.connection = 'disconnected'
      this._notify()
    })
    this.socket.addEventListener('error', () => {
      this.state.error = 'Gateway connection failed.'
      this._notify()
    })
  }

  greet(destinationId) {
    if (this.state.connection !== 'connected' || !this.socket) {
      throw new Error('Oma is not connected to a gateway')
    }
    const messageId = randomMessageId(this.fillRandom)
    const frame = createGreetFrame({
      sourceId: this.omaId,
      destinationId,
      messageId
    })
    this.state.interaction = { state: 'sending', destinationId, messageId }
    this.socket.send(frame)
    this._notify()
  }

  acceptIncoming() {
    if (!this.state.incoming || !this.socket) return
    const incoming = this.state.incoming
    this.socket.send(
      createInteractionDecisionFrame({
        sourceId: this.omaId,
        requestSourceId: incoming.sourceId,
        requestMessageId: incoming.messageId,
        messageId: randomMessageId(this.fillRandom)
      })
    )
    this.state.incoming = null
    this.state.interaction = {
      state: 'accepted',
      destinationId: incoming.sourceId,
      messageId: incoming.messageId
    }
    this._notify()
  }

  _onMessage(data) {
    if (typeof data !== 'string') {
      this._onFrame(data)
      return
    }

    let message
    try {
      message = JSON.parse(data)
    } catch {
      return
    }

    if (message.type === 'registered') {
      this.state.connection = 'connected'
      this.state.peers = Array.isArray(message.peers) ? message.peers : []
      if (
        this.state.interaction?.state === 'sending' &&
        !this.state.peers.some((peer) => peer.omaId === this.state.interaction.destinationId)
      ) {
        this.state.interaction = { ...this.state.interaction, state: 'unavailable' }
      }
      this.state.error = null
      this._notify()
    } else if (message.type === 'error') {
      this.state.error = message.message || 'Gateway rejected the request.'
      this._notify()
    }
  }

  _onFrame(data) {
    let frame
    try {
      frame = decodeOmaFrame(data)
    } catch {
      this.state.error = 'Gateway sent an invalid Oma frame.'
      this._notify()
      return
    }

    if (
      frame.typeName === 'INTERACTION_RESULT' &&
      this.state.interaction?.messageId === frame.payload.requestMessageId.toString('hex')
    ) {
      this.state.interaction = {
        ...this.state.interaction,
        state: RESULT_STATES[frame.payload.result] || 'failed'
      }
      this._notify()
    } else if (frame.typeName === 'INTERACTION_REQUEST') {
      this.state.incoming = {
        sourceId: frame.sourceId.toString('hex'),
        messageId: frame.messageId.toString('hex')
      }
      this._notify()
    }
  }

  _notify() {
    this.onChange(this.state)
  }
}
