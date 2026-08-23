const path = require('bare-path')
const Corestore = require('corestore')
const { spawn } = require('bare-subprocess')
const { test } = require('brittle')

const projectRoot = path.resolve(__dirname, '..')
const helperPath = path.join(__dirname, 'helpers', 'open-corestore.js')

test('a second process cannot open the same Corestore path', { timeout: 5000 }, async (t) => {
  const storage = await t.tmp()
  const store = new Corestore(storage)
  let child = null

  try {
    await store.ready()

    child = spawn(Bare.argv[0], [helperPath, storage], {
      cwd: projectRoot,
      stdio: ['ignore', 'pipe', 'pipe']
    })

    const result = await waitForChild(child, 2000)
    child = null

    t.not(result.code, 0)
    t.ok(result.stderr.includes('File descriptor could not be locked'), result.stderr)
  } finally {
    if (child) await stopChild(child)
    await store.close()
  }
})

function waitForChild(child, timeout) {
  return new Promise((resolve, reject) => {
    let stdout = ''
    let stderr = ''
    const timer = setTimeout(() => reject(new Error('Corestore lock probe timed out')), timeout)

    child.stdout.on('data', (data) => {
      stdout += data.toString()
    })
    child.stderr.on('data', (data) => {
      stderr += data.toString()
    })
    child.once('close', (code, signal) => {
      clearTimeout(timer)
      resolve({ code, signal, stdout, stderr })
    })
  })
}

function stopChild(child) {
  return new Promise((resolve) => {
    child.once('close', resolve)
    child.kill()
  })
}
