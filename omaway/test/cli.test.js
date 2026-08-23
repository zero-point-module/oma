const path = require('bare-path')
const { test } = require('brittle')
const { parseCli } = require('../lib/cli')

const WORLD = 'yyyoryarywdyqnyjbefoadeqbhebnrounoktcfaadrpbs8y7daxo'
const OMA = '0123456789abcdef0123456789abcdef'

test('root command returns help', (t) => {
  const result = parseCli([], { cwd: '/tmp' })
  t.is(result.action, 'help')
  t.ok(result.text.includes('run'))
})

test('publisher run returns validated configuration', (t) => {
  const result = parseCli(['run', '--publisher', '--storage', './data'], { cwd: '/tmp' })
  t.alike(result.config, {
    role: 'publisher',
    world: null,
    oma: null,
    storage: path.resolve('/tmp', './data'),
    updates: true
  })
})

test('reader run returns decoded world and optional Oma', (t) => {
  const result = parseCli(
    ['run', '--world', WORLD, '--oma', OMA, '--storage', '../data', '--no-updates'],
    { cwd: '/tmp/work' }
  )
  t.is(result.config.role, 'reader')
  t.is(result.config.world.byteLength, 32)
  t.is(result.config.oma, OMA)
  t.is(result.config.storage, '/tmp/data')
  t.is(result.config.updates, false)
})

test('run rejects invalid role and identifiers', (t) => {
  t.exception(() => parseCli(['run', '--storage', '/tmp/x']), /world/)
  t.exception(
    () => parseCli(['run', '--publisher', '--world', WORLD, '--storage', '/tmp/x']),
    /mutually exclusive/
  )
  t.exception(() => parseCli(['run', '--world', 'bad', '--storage', '/tmp/x']), /world key/i)
  t.exception(
    () => parseCli(['run', '--publisher', '--oma', '0'.repeat(32), '--storage', '/tmp/x']),
    /Oma ID/
  )
  t.exception(
    () => parseCli(['run', '--publisher', '--oma', 'A'.repeat(32), '--storage', '/tmp/x']),
    /Oma ID/
  )
})

test('publisher and reader require storage', (t) => {
  t.exception(() => parseCli(['run', '--publisher']), /storage/)
  t.exception(() => parseCli(['run', '--world', WORLD]), /storage/)
})

test('help and version are one-shot actions', (t) => {
  t.is(parseCli(['--help']).action, 'help')
  const version = parseCli(['--version'])
  t.is(version.action, 'version')
  t.ok(version.text.includes('0.1.1'))
})
