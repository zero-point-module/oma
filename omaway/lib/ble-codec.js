const { BLE, ERROR_CODES, PROTOCOL_VERSION, TIMEOUTS_MS } = require('./protocol-constants')
const { decodeFrame } = require('./protocol-codec')

const FRAGMENT_MAGIC = 0xa7
const fragmentWireCodes = Object.freeze({
  FRAGMENT_ORDER: ERROR_CODES.FRAGMENT_ORDER,
  FRAGMENT_TIMEOUT: ERROR_CODES.FRAGMENT_TIMEOUT
})

class BleFragmentError extends Error {
  constructor(reason) {
    super(reason)
    this.name = 'BleFragmentError'
    this.reason = reason
    this.wireCode = fragmentWireCodes[reason] ?? null
  }
}

function parseFragment(fragment) {
  if (
    !Buffer.isBuffer(fragment) ||
    fragment.length < BLE.FRAGMENT_HEADER_BYTES ||
    fragment.length > BLE.GATT_VALUE_BYTES
  ) {
    throw new BleFragmentError('INVALID_FRAGMENT_LENGTH')
  }
  if (fragment[0] !== FRAGMENT_MAGIC) {
    throw new BleFragmentError('INVALID_FRAGMENT_MAGIC')
  }
  if (fragment[1] !== PROTOCOL_VERSION) {
    throw new BleFragmentError('UNSUPPORTED_FRAGMENT_VERSION')
  }

  const transferId = fragment.readUInt16BE(2)
  const fragmentIndex = fragment[4]
  const fragmentCount = fragment[5]
  const chunkLength = fragment[6]

  if (transferId === 0) throw new BleFragmentError('INVALID_TRANSFER_ID')
  if (fragmentCount < 1 || fragmentCount > BLE.MAX_FRAGMENTS) {
    throw new BleFragmentError('INVALID_FRAGMENT_COUNT')
  }
  if (fragmentIndex >= fragmentCount) throw new BleFragmentError('INVALID_FRAGMENT_INDEX')
  if (chunkLength > BLE.FRAGMENT_PAYLOAD_BYTES) {
    throw new BleFragmentError('INVALID_CHUNK_LENGTH')
  }
  if (fragment.length !== BLE.FRAGMENT_HEADER_BYTES + chunkLength) {
    throw new BleFragmentError('INVALID_FRAGMENT_LENGTH')
  }
  if (fragment[7] !== 0) throw new BleFragmentError('INVALID_FRAGMENT_RESERVED')
  if (fragmentIndex + 1 < fragmentCount && chunkLength !== BLE.FRAGMENT_PAYLOAD_BYTES) {
    throw new BleFragmentError('INVALID_CHUNK_LENGTH')
  }

  return {
    transferId,
    fragmentIndex,
    fragmentCount,
    chunk: fragment.subarray(BLE.FRAGMENT_HEADER_BYTES)
  }
}

function fragmentFrame(frame, transferId) {
  if (!Number.isInteger(transferId) || transferId < 1 || transferId > 0xffff) {
    throw new RangeError('invalid BLE transfer id')
  }

  decodeFrame(frame)
  const fragmentCount = Math.ceil(frame.length / BLE.FRAGMENT_PAYLOAD_BYTES)
  const fragments = []

  for (let index = 0; index < fragmentCount; index++) {
    const chunk = frame.subarray(
      index * BLE.FRAGMENT_PAYLOAD_BYTES,
      (index + 1) * BLE.FRAGMENT_PAYLOAD_BYTES
    )
    const fragment = Buffer.alloc(BLE.FRAGMENT_HEADER_BYTES + chunk.length)

    fragment[0] = FRAGMENT_MAGIC
    fragment[1] = PROTOCOL_VERSION
    fragment.writeUInt16BE(transferId, 2)
    fragment[4] = index
    fragment[5] = fragmentCount
    fragment[6] = chunk.length
    fragment[7] = 0
    chunk.copy(fragment, BLE.FRAGMENT_HEADER_BYTES)
    fragments.push(fragment)
  }

  return fragments
}

class FragmentReassembler {
  constructor({ onError = noop, setTimer = setTimeout, clearTimer = clearTimeout } = {}) {
    this.onError = onError
    this.setTimer = setTimer
    this.clearTimer = clearTimer
    this.timer = null
    this.timeoutGeneration = 0
    this.lastCompletedFragment = null
    this._reset()
  }

  push(fragment) {
    const { transferId, fragmentIndex, fragmentCount, chunk } = parseFragment(fragment)

    if (this.transferId === null) {
      if (this.lastCompletedFragment?.equals(fragment)) return null
      if (fragmentIndex !== 0) this._cancel('FRAGMENT_ORDER')
      this.transferId = transferId
      this.fragmentCount = fragmentCount
    } else {
      if (this.lastFragment?.equals(fragment)) return null
      if (
        transferId !== this.transferId ||
        fragmentCount !== this.fragmentCount ||
        fragmentIndex !== this.chunks.length
      ) {
        this._cancel('FRAGMENT_ORDER')
      }
    }

    this.chunks.push(Buffer.from(chunk))
    this.lastFragment = Buffer.from(fragment)

    if (fragmentIndex + 1 < fragmentCount) {
      this._scheduleTimeout()
      return null
    }

    const frame = Buffer.concat(this.chunks)
    const completedFragment = Buffer.from(fragment)
    this._reset()
    decodeFrame(frame)
    this.lastCompletedFragment = completedFragment
    return frame
  }

  reset() {
    this._reset()
    this.lastCompletedFragment = null
  }

  _cancel(reason) {
    this._reset()
    throw new BleFragmentError(reason)
  }

  _scheduleTimeout() {
    this._clearTimer()
    const generation = ++this.timeoutGeneration
    this.timer = this.setTimer(() => {
      if (generation !== this.timeoutGeneration) return
      this.timer = null
      if (this.transferId === null) return
      this._reset()
      this.onError(new BleFragmentError('FRAGMENT_TIMEOUT'))
    }, TIMEOUTS_MS.BLE_REASSEMBLY)
  }

  _clearTimer() {
    if (this.timer === null) return
    this.clearTimer(this.timer)
    this.timer = null
  }

  _reset() {
    this.timeoutGeneration++
    this._clearTimer()
    this.transferId = null
    this.fragmentCount = 0
    this.chunks = []
    this.lastFragment = null
  }
}

function noop() {}

module.exports = { BleFragmentError, FragmentReassembler, fragmentFrame }
