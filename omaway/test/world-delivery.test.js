const { test } = require('brittle')
const { createPublisherWorldDelivery } = require('../lib/world-delivery')

test('publisher world delivery fans out identical bytes to every reader route', async (t) => {
  const frame = Buffer.from('world-event')
  const committed = []
  const routes = [
    { omaId: 'reader-a', publisher: false, channel: { name: 'a' } },
    { omaId: 'publisher-peer', publisher: true, channel: { name: 'publisher' } },
    { omaId: 'reader-b', publisher: false, channel: { name: 'b' } }
  ]
  const bleDelivery = {
    reserve: () => ({ kind: 'local' }),
    commit(reservation, bytes, done) {
      committed.push(['local', reservation, Buffer.from(bytes)])
      done({ ok: true })
    },
    cancel() {
      t.fail('successful fan-out must not cancel local reservation')
    }
  }
  const deliver = createPublisherWorldDelivery({
    bleDelivery,
    listRoutes: () => routes,
    reservePearSend(channel) {
      return { kind: 'remote', channel }
    },
    commitPearSend(reservation, bytes, done) {
      committed.push([reservation.channel.name, reservation, Buffer.from(bytes)])
      done({ ok: true })
    },
    cancelPearSend() {
      t.fail('successful fan-out must not cancel remote reservations')
    }
  })

  const result = await deliver(frame)

  t.alike(
    committed.map(([name, , bytes]) => [name, bytes]),
    [
      ['local', frame],
      ['a', frame],
      ['b', frame]
    ]
  )
  t.alike(result, {
    local: { ok: true },
    remoteRoutes: [
      { omaId: 'reader-a', routeAck: { ok: true } },
      { omaId: 'reader-b', routeAck: { ok: true } }
    ]
  })
})

test('publisher world delivery cancels every reservation before partial fan-out', async (t) => {
  const cancelled = []
  let commits = 0
  const bleDelivery = {
    reserve: () => ({ kind: 'local' }),
    commit() {
      commits++
    },
    cancel(reservation) {
      cancelled.push(reservation.kind)
    }
  }
  const deliver = createPublisherWorldDelivery({
    bleDelivery,
    listRoutes: () => [
      { omaId: 'reader-a', publisher: false, channel: { name: 'a' } },
      { omaId: 'reader-b', publisher: false, channel: { name: 'b' } }
    ],
    reservePearSend(channel) {
      return channel.name === 'a' ? { kind: 'a', channel } : null
    },
    commitPearSend() {
      commits++
    },
    cancelPearSend(reservation) {
      cancelled.push(reservation.kind)
    }
  })

  const result = await deliver(Buffer.from('world-event'))

  t.alike(cancelled, ['local', 'a'])
  t.is(commits, 0)
  t.alike(result, {
    local: { ok: false, code: 'QUEUE_FULL' },
    remoteRoutes: [
      { omaId: 'reader-a', routeAck: { ok: false, code: 'QUEUE_FULL' } },
      { omaId: 'reader-b', routeAck: { ok: false, code: 'QUEUE_FULL' } }
    ]
  })
})
