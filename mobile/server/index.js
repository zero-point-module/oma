import { randomBytes } from 'node:crypto'
import { createReadStream, existsSync, statSync } from 'node:fs'
import { createServer } from 'node:http'
import { dirname, extname, join, normalize, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'

import { WebSocket, WebSocketServer } from 'ws'

import { DemoOma, DEMO_OMA_ID } from './demo-oma.js'
import { FrameHub } from './frame-hub.js'
import { SwarmRoom } from './swarm-room.js'
import { createInteractionResultFrame } from '../src/oma-protocol.js'

const moduleDirectory = dirname(fileURLToPath(import.meta.url))
const defaultStaticRoot = resolve(moduleDirectory, '../dist')
const MIME_TYPES = {
  '.css': 'text/css; charset=utf-8',
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png': 'image/png',
  '.webmanifest': 'application/manifest+json'
}

export async function createGatewayServer({
  host = '0.0.0.0',
  port = 8787,
  staticRoot = defaultStaticRoot,
  demo = false,
  swarm = false,
  world = process.env.OMA_WORLD || 'oma-submission-room',
  createRoom = (options) => new SwarmRoom(options)
} = {}) {
  const hub = new FrameHub()
  const demoOma = demo ? new DemoOma() : null
  const clientRooms = new Map()
  const pendingInteractions = new Map()
  const httpServer = createServer((request, response) => serveStatic(request, response, staticRoot))
  const sockets = new WebSocketServer({ server: httpServer, path: '/oma', maxPayload: 1024 })

  sockets.on('connection', (socket) => {
    let registered = false

    socket.on('message', (data, isBinary) => {
      try {
        if (!registered) {
          if (isBinary) throw new Error('register before sending Oma frames')
          const message = JSON.parse(data.toString())
          if (message?.type !== 'register') throw new Error('invalid registration')
          hub.addClient(socket, message.omaId, message)
          registered = true
          sendPeerLists()
          if (swarm) {
            const room = createRoom({
              hub,
              connectedOmaId: message.omaId,
              world,
              onFrame: handleSwarmFrame,
              onRoutesChanged: sendPeerLists
            })
            clientRooms.set(socket, room)
            room.open().catch((error) => sendSocketError(socket, error))
          }
          return
        }

        if (!isBinary) throw new Error('Oma frames must be binary')
        const decoded = hub.receiveClientFrame(socket, data)
        if (decoded.typeName === 'INTERACTION_REQUEST') {
          pendingInteractions.set(interactionKey(decoded.sourceId, decoded.messageId), {
            destinationId: decoded.destinationId.toString('hex')
          })
        } else if (decoded.typeName === 'INTERACTION_DECISION') {
          const key = interactionKey(decoded.payload.requestSourceId, decoded.payload.requestMessageId)
          const pending = pendingInteractions.get(key)
          if (!pending || pending.destinationId !== decoded.sourceId.toString('hex')) {
            throw new Error('interaction decision does not match a pending request')
          }
          const resultSourceId = decoded.sourceId.toString('hex')
          const requestSourceId = decoded.payload.requestSourceId.toString('hex')
          for (const destinationId of [requestSourceId, resultSourceId]) {
            hub.routeGatewayFrame(
              createInteractionResultFrame({
                sourceId: resultSourceId,
                destinationId,
                requestSourceId,
                requestMessageId: decoded.payload.requestMessageId.toString('hex'),
                messageId: randomBytes(8).toString('hex'),
                result: decoded.payload.decision
              }),
              resultSourceId
            )
          }
          pendingInteractions.delete(key)
        }
        if (demoOma) {
          for (const responseFrame of demoOma.receive(data)) {
            hub.receiveSwarmFrame(responseFrame)
          }
        }
        console.log(`[mobile] ${decoded.typeName} ${decoded.sourceId.toString('hex').slice(-6)}`)
      } catch (error) {
        if (socket.readyState === WebSocket.OPEN) {
          socket.send(JSON.stringify({ type: 'error', message: error.message }))
        }
      }
    })

    socket.on('close', () => {
      hub.removeClient(socket)
      const room = clientRooms.get(socket)
      clientRooms.delete(socket)
      room?.close().catch((error) => console.log(`[swarm] close failed: ${error.message}`))
      sendPeerLists()
    })
  })

  function handleSwarmFrame(frame, peer) {
    const decoded = hub.receiveSwarmFrame(frame, peer)
    if (decoded.typeName === 'INTERACTION_REQUEST') {
      pendingInteractions.set(interactionKey(decoded.sourceId, decoded.messageId), {
        destinationId: decoded.destinationId.toString('hex')
      })
    }
    return decoded
  }

  function sendPeerLists() {
    for (const [client] of hub.clientEntries()) {
      const realPeers = hub.peersFor(client)
      const peers = realPeers.length || !demoOma
        ? realPeers
        : [{ omaId: DEMO_OMA_ID, presence: 1, name: 'Tex', avatar: 'tex', device: 'demo' }]
      if (client.readyState === WebSocket.OPEN) {
        client.send(JSON.stringify({ type: 'registered', peers }))
      }
    }
  }

  await new Promise((resolveListen, rejectListen) => {
    httpServer.once('error', rejectListen)
    httpServer.listen(port, host, () => {
      httpServer.off('error', rejectListen)
      resolveListen()
    })
  })

  const address = httpServer.address()
  return {
    host,
    port: typeof address === 'object' && address ? address.port : port,
    close: async () => {
      await Promise.allSettled([...clientRooms.values()].map((room) => room.close()))
      clientRooms.clear()
      for (const socket of sockets.clients) socket.terminate()
      await new Promise((resolveClose) => sockets.close(resolveClose))
      await new Promise((resolveClose, rejectClose) =>
        httpServer.close((error) => (error ? rejectClose(error) : resolveClose()))
      )
    }
  }
}

function serveStatic(request, response, staticRoot) {
  const urlPath = new URL(request.url || '/', 'http://localhost').pathname
  const relativePath = urlPath === '/' ? 'index.html' : urlPath.slice(1)
  const filePath = normalize(join(staticRoot, relativePath))

  if (!filePath.startsWith(normalize(staticRoot)) || !existsSync(filePath) || !statSync(filePath).isFile()) {
    response.writeHead(404, { 'content-type': 'text/plain; charset=utf-8' })
    response.end('Not found')
    return
  }

  response.writeHead(200, {
    'cache-control': 'no-store',
    'content-type': MIME_TYPES[extname(filePath)] || 'application/octet-stream'
  })
  createReadStream(filePath).pipe(response)
}

const invokedPath = process.argv[1] ? resolve(process.argv[1]) : ''
if (invokedPath === fileURLToPath(import.meta.url)) {
  const gateway = await createGatewayServer({
    port: Number(process.env.PORT || 8787),
    demo: process.env.OMA_DEMO === '1',
    swarm: process.env.OMA_SWARM !== '0'
  })
  console.log(`Oma mobile demo: http://localhost:${gateway.port}`)
}

function interactionKey(sourceId, messageId) {
  return `${sourceId.toString('hex')}:${messageId.toString('hex')}`
}

function sendSocketError(socket, error) {
  if (socket.readyState === WebSocket.OPEN) {
    socket.send(JSON.stringify({ type: 'error', message: error.message }))
  }
}
