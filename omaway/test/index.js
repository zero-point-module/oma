const path = require('bare-path')
const { spawnSync } = require('bare-subprocess')
const { test } = require('brittle')
const pkg = require('../package.json')

require('./update-contract.test')
require('./worker-config.test')
require('./pear-handshake.test')
require('./pear-delivery.test')
require('./mux-replication.test')
require('./routing-table.test')
require('./frame-policy.test')
require('./message-id.test')
require('./frame-factory.test')
require('./world-log.test')
require('./world-delivery.test')
require('./console-commands.test')
require('./interaction-coordinator.test')
require('./router.test')
require('./dependencies.test')
require('./host-worker.test')
require('./ble-link.test')
require('./ble-operation-id.test')
require('./ble-delivery.test')
require('./world-key.test')
require('./world-store.test')
require('./storage-contention.test')
require('./two-peer-flow.test')
require('./task16.test')
require('./cli.test')

const root = path.resolve(__dirname, '..')

test('omaway --version', (t) => {
  const result = spawnSync(Bare.argv[0], [path.join(root, 'bin.mjs'), '--version'], { cwd: root })

  t.is(result.status, 0, result.stderr.toString())
  t.is(result.stdout.toString(), `omaway v${pkg.version}\n`)
})

test('Omaway commands use the Omaway executable name', (t) => {
  t.is(pkg.name, 'omaway')
  t.is(pkg.productName, 'omaway')
  t.is(pkg.bin, 'bin.mjs')
  t.is(pkg.devDependencies['bare-subprocess'], '^5.2.3')
  t.ok(
    pkg.scripts.start.startsWith('node ./node_modules/bare-runtime/bin/bare bin.mjs'),
    'the development command uses the local Bare runtime'
  )
  t.is(pkg.scripts.test, 'npm run test:bare && npm run test:node')
  t.is(pkg.scripts['test:node'], 'node --test test/protocol.test.js test/ble-codec.test.js')

  const buildScripts = Object.entries(pkg.scripts).filter(([name]) => name.startsWith('make:'))
  t.is(buildScripts.length, 6)

  for (const [name, command] of buildScripts) {
    t.ok(command.includes('--name omaway '), name)
  }
})
