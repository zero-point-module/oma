import process from 'bare-process'
import os from 'bare-os'
import path from 'bare-path'
import { isWindows } from 'which-runtime'
import pkg from './package.json'
import cli from './lib/cli.js'
import consoleCommands from './lib/console-commands.js'
import statusView from './lib/status-view.js'

const appName = pkg.productName || pkg.name
const isDev = path.basename(Bare.argv[0]) === (isWindows ? 'bare.exe' : 'bare')

let parsed
try {
  parsed = cli.parseCli(Bare.argv.slice(isDev ? 2 : 1))
} catch (err) {
  console.error(err.message)
  Bare.exit(1)
}

if (parsed.action !== 'run') {
  console.log(parsed.text)
  Bare.exit()
}

const [{ default: App }, { default: ble }] = await Promise.all([
  import('./app.js'),
  import('./lib/ble-link.js')
])
const config = parsed.config
let latestStatus = null

console.log(`Updates: ${config.updates === false ? 'disabled' : 'enabled'}`)

const app = new App({
  dir: config.storage,
  config,
  app: isDev ? null : os.execPath(),
  updates: config.updates,
  version: pkg.version,
  upgrade: pkg.upgrade,
  name: isWindows ? appName + '.exe' : appName,
  createBleLink: ble.supportsAppleBluetooth(os.platform())
    ? (options) => new ble.BleLink(options)
    : null
})

app.on('message', (message) => console.log(message))
app.on('status', (status) => {
  latestStatus = status
  console.log(statusView.formatStatus(status))
})
app.on('ble-state', (state) =>
  console.log('[ble]', state.state, state.omaId || state.bluetoothState || '')
)
app.on('ble-event', (data) => console.log('[ble] event bytes:', data.byteLength))
app.on('updating', () => console.log('[updater] getting new update'))
app.on('updating-delta', (delta) => console.log('[updater]', delta))
app.on('updated', () => console.log('[updater] update complete... applying'))
app.on('update-applied', () =>
  console.log('[updater] applied update, restart to run latest version')
)
app.on('error', (err) => console.error('[app:error]', err))

let shuttingDown = null
let controller = null
function shutdown(code = 0) {
  if (shuttingDown) return shuttingDown
  shuttingDown = (async () => {
    if (controller) await controller.close()
    await app.exit(code)
  })()
  return shuttingDown
}

process.on('SIGHUP', () => shutdown(129))
process.on('SIGINT', () => shutdown(130))
process.on('SIGQUIT', () => shutdown(131))
process.on('SIGTERM', () => shutdown(143))

try {
  await app.ready()
  console.log('\nCLI ready. Press Ctrl+C to stop.\n')
  if (process.stdin.isTTY === true) startConsole()
} catch (err) {
  console.error('[app:error]', err)
  await app.close().finally(() => Bare.exit(1))
}

function startConsole() {
  controller = consoleCommands.createConsoleController({
    role: config.role,
    status() {
      return { type: 'status', status: latestStatus }
    },
    moodBoost: () => app.moodBoost(),
    quit() {
      setTimeout(() => shutdown(0), 0)
    }
  })
  let buffered = ''
  process.stdin.on('data', (chunk) => {
    buffered += chunk.toString()
    let newline
    while ((newline = buffered.indexOf('\n')) !== -1) {
      const line = buffered.slice(0, newline)
      buffered = buffered.slice(newline + 1)
      controller.execute(line).then(printConsoleResult, (error) => console.error(error.message))
    }
  })
  process.stdin.resume()
  printHelp()
}

function printConsoleResult(result) {
  if (result.type === 'help') return printHelp()
  if (result.type === 'status') {
    return console.log(
      result.status ? statusView.formatStatus(result.status) : 'status unavailable'
    )
  }
  if (result.type === 'invalid') return console.error(result.message || result.code)
  if (result.type === 'mood-boost') {
    console.log('[world] mood-boost command sent')
  }
}

function printHelp() {
  const commands = ['status', 'help', 'quit']
  if (config.role === 'publisher') commands.push('mood-boost')
  console.log(commands.join('\n'))
}
