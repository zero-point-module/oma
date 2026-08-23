import assert from 'node:assert/strict'
import test from 'node:test'
import WebSocket from 'ws'

import { createGatewayServer } from '../server/index.js'
import { createGreetFrame, decodeOmaFrame } from '../src/oma-protocol.js'
import { DEMO_OMA_ID } from '../server/demo-oma.js'

const MOBILE_ID = '000102030405060708090a0b0c0d0e0f'

test('gateway server completes a mobile greet through its demo OMA', async (t) => {
  const gateway = await createGatewayServer({
    host: '127.0.0.1',
    port: 0,
    demo: true,
    swarm: false
  })
  t.after(() => gateway.close())

  const socket = new WebSocket(`ws://127.0.0.1:${gateway.port}/oma`)
  t.after(() => socket.close())
  await once(socket, 'open')

  socket.send(JSON.stringify({ type: 'register', omaId: MOBILE_ID }))
  const [registration] = await once(socket, 'message')
  const registered = JSON.parse(registration.toString())
  assert.equal(registered.type, 'registered')
  assert.deepEqual(registered.peers, [{
    omaId: DEMO_OMA_ID,
    presence: 1,
    name: 'Tex',
    avatar: 'tex',
    device: 'demo'
  }])

  const responsePromise = collectBinaryMessages(socket, 2)
  socket.send(
    createGreetFrame({
      sourceId: MOBILE_ID,
      destinationId: DEMO_OMA_ID,
      messageId: '0000000100000001'
    })
  )

  const responses = await responsePromise

  assert.equal(responses[0].typeName, 'ACK')
  assert.equal(responses[1].typeName, 'INTERACTION_RESULT')
  assert.equal(responses[1].payload.result, 1)
})

test('gateway server opens and closes the configured swarm room', async () => {
  const calls = []
  const gateway = await createGatewayServer({
    host: '127.0.0.1',
    port: 0,
    demo: false,
    swarm: true,
    world: 'test-room',
    createRoom: (options) => ({
      open: async () => calls.push(['open', options.world]),
      close: async () => calls.push(['close', options.world])
    })
  })

  const socket = new WebSocket(`ws://127.0.0.1:${gateway.port}/oma`)
  await once(socket, 'open')
  socket.send(JSON.stringify({ type: 'register', omaId: MOBILE_ID }))
  await once(socket, 'message')

  await gateway.close()

  assert.deepEqual(calls, [
    ['open', 'test-room'],
    ['close', 'test-room']
  ])
})

function once(emitter, event) {
  return new Promise((resolve, reject) => {
    const onError = (error) => {
      emitter.off(event, onEvent)
      reject(error)
    }
    const onEvent = (...args) => {
      emitter.off('error', onError)
      resolve(args)
    }
    emitter.once('error', onError)
    emitter.once(event, onEvent)
  })
}

function collectBinaryMessages(socket, count) {
  return new Promise((resolve) => {
    const messages = []
    const onMessage = (data, isBinary) => {
      if (!isBinary) return
      messages.push(decodeOmaFrame(data))
      if (messages.length !== count) return
      socket.off('message', onMessage)
      resolve(messages)
    }
    socket.on('message', onMessage)
  })
}
