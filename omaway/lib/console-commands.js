function parseConsoleCommand(line, { role }) {
  const type = String(line).trim()
  if (type === 'status' || type === 'help' || type === 'quit') return { type }
  if (type === 'mood-boost') {
    if (role === 'publisher') return { type }
    return {
      type: 'invalid',
      code: 'PUBLISHER_ONLY',
      message: 'mood-boost is available only to the publisher'
    }
  }
  return { type: 'invalid', code: 'UNKNOWN_COMMAND' }
}

function createConsoleController(options) {
  const { role, status, moodBoost, quit } = options
  let open = true
  let tail = Promise.resolve()
  let closePromise = null

  function execute(line) {
    if (!open) return Promise.resolve({ type: 'invalid', code: 'CONSOLE_CLOSED' })
    const command = parseConsoleCommand(line, { role })
    if (command.type === 'invalid' || command.type === 'help') return Promise.resolve(command)
    const action = command.type === 'status' ? status : command.type === 'quit' ? quit : moodBoost
    const result = tail.then(async () => {
      const value = await action()
      return value === undefined ? command : value
    })
    tail = result.catch(() => {})
    return result
  }

  function close() {
    if (closePromise) return closePromise
    open = false
    closePromise = tail.then(() => {})
    return closePromise
  }

  return { execute, close }
}

module.exports = { parseConsoleCommand, createConsoleController }
