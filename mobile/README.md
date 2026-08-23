# Oma Mobile Demo

A bounded browser compatibility demo for Oma. Each device owns a persistent OMA identity, sends protocol version 1 frames through a local WebSocket bridge, and can join the `oma/1` Hyperswarm/Protomux room.

## Run

```sh
npm install
npm run build
npm start
```

The default server joins the room derived from `oma-submission-room` when a browser OMA registers. With only one device connected, the interface reports that no OMAs are nearby.

## Two-gateway swarm demo

Run one gateway for the phone and one for the computer:

```sh
PORT=8787 OMA_SWARM=1 OMA_WORLD=oma-submission-room node server/index.js
PORT=8788 OMA_SWARM=1 OMA_WORLD=oma-submission-room node server/index.js
```

Expose port `8787` to the phone and open `http://localhost:8788` on the computer. Each registered browser gets one v1 `oma/1` swarm endpoint. Their canonical `GREET`, decision, and result frames pass between the two gateways without modification.

## Connect to another room

```sh
OMA_WORLD=<room-phrase-or-64-character-world-key> npm start
```

## Optional synthetic protocol check

```sh
OMA_DEMO=1 npm start
```

This explicit test mode adds a synthetic Tex peer. It is disabled by default. Set `OMA_SWARM=0` only when an offline local demo is required.

## Boundaries

- The browser does not run Hyperswarm directly. The local bridge joins the Pear room for it.
- Protocol frames are unchanged and use the shared codec in `../omaway/lib/`.
- The demo supports identity, peer presence, `GREET`, result, and error states.
- Text chat, voice transport, background mobile operation, and native packaging are outside this demo.
