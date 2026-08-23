const path = require('bare-path')

const MAX_CONFIG_BYTES = 4096
const MAX_BOOTSTRAP_ENTRIES = 16

function encodeWorkerConfig(config) {
  const validated = validateWorkerConfig(config)
  const encoded = JSON.stringify({
    ...validated,
    world: validated.world === null ? null : validated.world.toString('base64')
  })
  if (Buffer.byteLength(encoded) > MAX_CONFIG_BYTES) throw new Error('Worker config is too large')
  return encoded
}

function decodeWorkerConfig(encoded) {
  if (typeof encoded !== 'string' || Buffer.byteLength(encoded) > MAX_CONFIG_BYTES) {
    throw new Error('Worker config is invalid')
  }
  let value
  try {
    value = JSON.parse(encoded)
  } catch {
    throw new Error('Worker config is invalid')
  }
  if (value.world !== null) {
    if (typeof value.world !== 'string') throw new Error('Worker world key is invalid')
    const world = Buffer.from(value.world, 'base64')
    if (world.toString('base64') !== value.world) throw new Error('Worker world key is invalid')
    value.world = world
  }
  return validateWorkerConfig(value)
}

function validateWorkerConfig(config) {
  if (!config || typeof config !== 'object' || Array.isArray(config)) {
    throw new Error('Worker config is invalid')
  }
  const allowed = new Set(['role', 'world', 'storage', 'updates', 'bootstrap', 'oma'])
  for (const key of Object.keys(config)) {
    if (!allowed.has(key)) throw new Error(`Unknown worker config field: ${key}`)
  }
  if (config.role !== 'publisher' && config.role !== 'reader') {
    throw new Error('Worker role is invalid')
  }
  if (
    typeof config.storage !== 'string' ||
    config.storage.length === 0 ||
    !path.isAbsolute(config.storage)
  ) {
    throw new Error('Worker storage is invalid')
  }
  if (typeof config.updates !== 'boolean') throw new Error('Worker updates setting is invalid')
  if (config.oma !== null && !/^[0-9a-f]{32}$/.test(config.oma || '')) {
    throw new Error('Worker Oma ID is invalid')
  }
  if (config.oma !== null && /^0+$/.test(config.oma)) {
    throw new Error('Worker Oma ID is invalid')
  }
  if (config.role === 'publisher' && config.world !== null) {
    throw new Error('Publisher world must be null')
  }
  if (config.role === 'reader' && (!Buffer.isBuffer(config.world) || config.world.length !== 32)) {
    throw new Error('Reader world key must be 32 bytes')
  }

  const result = {
    role: config.role,
    world: config.world === null ? null : Buffer.from(config.world),
    storage: config.storage,
    updates: config.updates,
    oma: config.oma === undefined ? null : config.oma
  }
  if (config.bootstrap !== undefined) {
    if (!Array.isArray(config.bootstrap) || config.bootstrap.length > MAX_BOOTSTRAP_ENTRIES) {
      throw new Error('Worker bootstrap list is invalid')
    }
    result.bootstrap = config.bootstrap.map((entry) => {
      if (!entry || (entry.host !== '127.0.0.1' && entry.host !== '::1')) {
        throw new Error('Worker bootstrap host must be loopback')
      }
      if (!Number.isInteger(entry.port) || entry.port < 1 || entry.port > 65535) {
        throw new Error('Worker bootstrap port is invalid')
      }
      if (Object.keys(entry).some((key) => key !== 'host' && key !== 'port')) {
        throw new Error('Worker bootstrap entry is invalid')
      }
      return { host: entry.host, port: entry.port }
    })
  }
  return result
}

module.exports = {
  MAX_BOOTSTRAP_ENTRIES,
  MAX_CONFIG_BYTES,
  decodeWorkerConfig,
  encodeWorkerConfig,
  validateWorkerConfig
}
