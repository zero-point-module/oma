const Corestore = require('corestore')

const WORLD_NAMESPACE = 'oma/world/v1'
const WORLD_CORE_NAME = 'world'

async function openWorldStore({ storage, role, worldKey = null }) {
  if (role !== 'publisher' && role !== 'reader') throw new Error('Role must be publisher or reader')

  if (role === 'reader') {
    if (!Buffer.isBuffer(worldKey) || worldKey.byteLength !== 32) {
      throw new Error('Reader world key must be exactly 32 bytes')
    }
  }

  const store = new Corestore(storage)
  let namespace = null
  let core = null
  let closePromise = null

  const close = () => {
    if (closePromise) return closePromise

    closePromise = (async () => {
      let firstError = null
      const attempt = async (resource) => {
        if (!resource) return
        try {
          await resource.close()
        } catch (error) {
          if (firstError === null) firstError = error
        }
      }

      await attempt(core)
      await attempt(namespace)
      await attempt(store)
      if (firstError) throw firstError
    })()

    return closePromise
  }

  try {
    await store.ready()
    namespace = store.namespace(WORLD_NAMESPACE)
    await namespace.ready()
    core =
      role === 'publisher'
        ? namespace.get({ name: WORLD_CORE_NAME, writable: true })
        : namespace.get({ key: worldKey, writable: false })
    await core.ready()

    if (role === 'publisher' && !core.writable) {
      throw new Error('Publisher world core is not writable')
    }

    if (role === 'reader' && core.writable) throw new Error('Reader world core is writable')

    return {
      store,
      session: namespace,
      core,
      key: core.key,
      discoveryKey: core.discoveryKey,
      writable: core.writable,
      close
    }
  } catch (error) {
    await close().catch(() => {})
    throw error
  }
}

module.exports = { openWorldStore }
