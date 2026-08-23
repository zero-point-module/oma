const OMA_ID_KEY = 'oma.mobile.id'
const OMA_ID_PATTERN = /^[0-9a-f]{32}$/

export function getOrCreateOmaId(
  storage = globalThis.localStorage,
  fillRandom = (bytes) => globalThis.crypto.getRandomValues(bytes)
) {
  const stored = storage.getItem(OMA_ID_KEY)
  if (OMA_ID_PATTERN.test(stored || '') && !/^0+$/.test(stored)) return stored

  const bytes = new Uint8Array(16)
  do {
    fillRandom(bytes)
  } while (bytes.every((byte) => byte === 0))

  const omaId = Array.from(bytes, (byte) => byte.toString(16).padStart(2, '0')).join('')
  storage.setItem(OMA_ID_KEY, omaId)
  return omaId
}
