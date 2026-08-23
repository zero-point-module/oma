const { test } = require('brittle')
const { parseConsoleCommand, createConsoleController } = require('../lib/console-commands')

test('console parser recognizes exact commands and role-gates mood boost', (t) => {
  for (const role of ['publisher', 'reader']) {
    for (const type of ['status', 'help', 'quit']) {
      t.alike(parseConsoleCommand(`  ${type}\n`, { role }), { type })
    }
  }
  t.alike(parseConsoleCommand('mood-boost', { role: 'publisher' }), { type: 'mood-boost' })
  t.alike(parseConsoleCommand('mood-boost', { role: 'reader' }), {
    type: 'invalid',
    code: 'PUBLISHER_ONLY',
    message: 'mood-boost is available only to the publisher'
  })
  t.alike(parseConsoleCommand('', { role: 'publisher' }), {
    type: 'invalid',
    code: 'UNKNOWN_COMMAND'
  })
  t.alike(parseConsoleCommand('STATUS', { role: 'publisher' }), {
    type: 'invalid',
    code: 'UNKNOWN_COMMAND'
  })
})

test('controller dispatches actions without printing or sending reader mood boost', async (t) => {
  const calls = []
  const controller = createConsoleController({
    role: 'reader',
    status: () => calls.push('status'),
    moodBoost: () => calls.push('mood'),
    quit: () => calls.push('quit')
  })
  t.alike(await controller.execute('mood-boost'), {
    type: 'invalid',
    code: 'PUBLISHER_ONLY',
    message: 'mood-boost is available only to the publisher'
  })
  await controller.execute('status')
  await controller.execute('quit')
  t.alike(calls, ['status', 'quit'])
  t.alike(await controller.execute('help'), { type: 'help' })
})

test('publisher controller serializes concurrent commands and close awaits active action', async (t) => {
  const calls = []
  let release
  const blocked = new Promise((resolve) => (release = resolve))
  const controller = createConsoleController({
    role: 'publisher',
    status: () => {},
    moodBoost: async () => {
      calls.push('mood')
      if (calls.length === 1) await blocked
    },
    quit: () => {}
  })
  const first = controller.execute('mood-boost')
  const second = controller.execute('mood-boost')
  const closing = controller.close()
  await Promise.resolve()
  t.is(calls.length, 1)
  t.alike(await controller.execute('status'), { type: 'invalid', code: 'CONSOLE_CLOSED' })
  release()
  await Promise.all([first, second, closing])
  t.alike(calls, ['mood', 'mood'])
})
