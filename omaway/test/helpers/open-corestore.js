const Corestore = require('corestore')

open().catch((error) => {
  console.error(JSON.stringify({ code: error.code || null, message: error.message }))
  Bare.exitCode = 1
})

async function open() {
  const store = new Corestore(Bare.argv[2])

  try {
    await store.ready()
    await store.close()
    Bare.exitCode = 0
  } catch (error) {
    console.error(
      JSON.stringify({
        code: error.code || null,
        message: error.message
      })
    )
    await store.close().catch(() => {})
    Bare.exitCode = 1
  }
}
