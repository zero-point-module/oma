const path = require('bare-path')
const process = require('bare-process')
const { command, flag, summary } = require('paparam')
const pkg = require('../package.json')
const { decodeWorldKey } = require('./world-key')

const OMA_ID = /^[0-9a-f]{32}$/
const ZERO_OMA_ID = /^0{32}$/

function createCommand() {
  const run = command(
    'run',
    summary('Start Omaway as a world publisher or reader'),
    flag('--publisher', 'Open the local writable world'),
    flag('--world <key>', 'Join the canonical z32 world key'),
    flag('--oma <id>', 'Require one 16-byte lowercase hexadecimal Oma ID'),
    flag('--storage <dir>', 'Use this persistent data directory'),
    flag('--no-updates', 'Disable Pear OTA for this run')
  )
  const root = command(
    pkg.productName || pkg.name,
    summary(pkg.description),
    flag('--version|-v', 'Print the current version'),
    run
  )
  return { root, run }
}

function parseCli(argv, options = {}) {
  const { root, run } = createCommand()
  const cwd = options.cwd || process.cwd()

  if (argv.length === 0) return { action: 'help', text: root.help() }
  if (argv.length === 1 && (argv[0] === '--help' || argv[0] === '-h')) {
    return { action: 'help', text: root.help() }
  }
  if (argv.length === 1 && (argv[0] === '--version' || argv[0] === '-v')) {
    return { action: 'version', text: `${pkg.productName || pkg.name} v${pkg.version}` }
  }
  if (argv.length === 2 && argv[0] === 'run' && (argv[1] === '--help' || argv[1] === '-h')) {
    return { action: 'help', text: root.help('run') }
  }

  const parsed = root.parse(argv, { run: false, silent: true, sync: true })
  if (parsed === null) {
    const detail = root.bailed && root.bailed.output
    throw new Error(detail || 'Invalid command')
  }

  const publisher = run.flags.publisher === true
  const worldText = run.flags.world
  if (publisher && worldText) throw new Error('--publisher and --world are mutually exclusive')
  if (!publisher && !worldText) throw new Error('A reader must supply --world')
  if (!run.flags.storage) throw new Error('Every run must supply --storage')
  if (run.flags.oma && (!OMA_ID.test(run.flags.oma) || ZERO_OMA_ID.test(run.flags.oma))) {
    throw new Error('Oma ID must be 32 lowercase hexadecimal characters and non-zero')
  }

  return {
    action: 'run',
    config: {
      role: publisher ? 'publisher' : 'reader',
      world: publisher ? null : decodeWorldKey(worldText),
      oma: run.flags.oma || null,
      storage: path.resolve(cwd, run.flags.storage),
      updates: run.flags.updates !== false
    }
  }
}

module.exports = { createCommand, parseCli }
