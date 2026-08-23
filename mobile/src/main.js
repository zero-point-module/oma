import { getOrCreateOmaId } from './oma-identity.js'
import { OmaSession } from './oma-session.js'

const app = document.querySelector('#app')
const gatewayLabel = document.querySelector('#gateway-label')
const peer = document.querySelector('#peer')
const peerPortrait = document.querySelector('#peer-portrait')
const peerName = document.querySelector('#peer-name')
const peerPresence = document.querySelector('#peer-presence')
const localCreature = document.querySelector('#local-creature')
const localName = document.querySelector('#local-name')
const localKind = document.querySelector('#local-kind')
const shortId = document.querySelector('#short-id')
const stateLine = document.querySelector('#state-line')
const stateDetail = document.querySelector('#state-detail')
const resultSignal = document.querySelector('#result-signal')
const greetButton = document.querySelector('#greet-button')
const greetLabel = document.querySelector('#greet-label')

const omaId = getOrCreateOmaId()
const isPhone = /Android|iPhone|iPad|iPod|Mobile/i.test(navigator.userAgent)
const profile = isPhone
  ? { name: 'Merle', avatar: 'merle', device: 'phone' }
  : { name: 'Tex', avatar: 'tex', device: 'computer' }

shortId.textContent = omaId.slice(-6)
localName.textContent = profile.name
localKind.textContent = `your ${profile.device} oma`
localCreature.src = `/assets/${profile.avatar}.png`
localCreature.alt = `${profile.name}, your Oma`

const socketProtocol = location.protocol === 'https:' ? 'wss:' : 'ws:'
const gatewayUrl = `${socketProtocol}//${location.host}/oma`
const session = new OmaSession({ omaId, ...profile, onChange: render })

session.connect(gatewayUrl)
greetButton.addEventListener('click', () => {
  if (session.state.incoming) {
    session.acceptIncoming()
    return
  }
  const destination = session.state.peers[0]?.omaId
  if (destination) session.greet(destination)
})

function render(state) {
  const incomingPeer = state.incoming
    ? state.peers.find((candidate) => candidate.omaId === state.incoming.sourceId)
    : null
  const selectedPeer = incomingPeer || state.peers[0]
  const selectedName = selectedPeer?.name || 'another Oma'
  let phase = 'connecting'
  let line = 'Finding a path through omaway…'
  let detail = 'Your identity stays on this device.'
  let result = ''
  let buttonLabel = selectedPeer ? `Greet ${selectedName}` : 'No OMAs nearby'

  if (state.connection === 'connected' && !selectedPeer) {
    phase = 'empty'
    line = 'No OMAs nearby.'
    detail = 'Open this page on another device to bring one into range.'
  } else if (state.connection === 'connected') {
    phase = 'ready'
    line = `${selectedName} is nearby.`
    detail = `Send one protocol v1 greeting to the ${selectedPeer.device || 'other'} Oma.`
  }

  if (state.incoming) {
    phase = 'incoming'
    line = `${selectedName} wants to greet you.`
    detail = 'Accept the incoming OMA interaction.'
    buttonLabel = 'Accept greeting'
  } else if (state.interaction?.state === 'sending') {
    phase = 'sending'
    line = `Your greeting is crossing to ${selectedName}…`
    detail = `${profile.name} → omaway → ${selectedName}`
    buttonLabel = 'Relaying'
  } else if (state.interaction?.state === 'accepted') {
    phase = 'accepted'
    line = `${selectedName} accepted the greeting.`
    detail = 'The interaction returned as a valid OMA result.'
    result = 'connection made.'
    buttonLabel = `Greet ${selectedName}`
  } else if (state.interaction && state.interaction.state !== 'sending') {
    phase = 'error'
    line = `The greeting was ${state.interaction.state}.`
    detail = 'You can retry through the same gateway path.'
    result = 'message failed.'
    buttonLabel = 'Retry'
  }

  if (state.error) {
    phase = 'error'
    line = state.error
    detail = 'Check that the mobile gateway is still running.'
    result = 'gateway error.'
  }

  app.dataset.phase = phase
  gatewayLabel.textContent = gatewayText(state.connection)
  stateLine.textContent = line
  stateDetail.textContent = detail
  resultSignal.textContent = result
  greetLabel.textContent = buttonLabel
  greetButton.disabled =
    state.connection !== 'connected' ||
    (!selectedPeer && !state.incoming) ||
    state.interaction?.state === 'sending'

  peer.hidden = !selectedPeer
  if (selectedPeer) {
    peerName.textContent = selectedName
    peerPresence.textContent = 'online'
    peerPortrait.src = `/assets/${selectedPeer.avatar === 'tex' ? 'tex' : 'merle'}.png`
    peerPortrait.alt = selectedName
    peer.setAttribute('aria-label', `${selectedName}, nearby Oma online`)
  }
}

function gatewayText(connection) {
  if (connection === 'connected') return 'omaway online'
  if (connection === 'disconnected') return 'omaway offline'
  return 'finding omaway'
}