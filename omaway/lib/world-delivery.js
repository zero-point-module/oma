function createPublisherWorldDelivery(options) {
  const { bleDelivery, listRoutes, reservePearSend, commitPearSend, cancelPearSend } = options

  return async (frame) => {
    const localReservation = bleDelivery?.reserve()
    if (!localReservation) return queueFull([])

    const routes = (listRoutes?.() || []).filter((route) => route.publisher === false)
    const remotes = []

    for (const route of routes) {
      const reservation = reservePearSend(route.channel)
      if (!reservation) {
        safeCancel(() => bleDelivery.cancel(localReservation))
        for (const remote of remotes) safeCancel(() => cancelPearSend(remote.reservation))
        return queueFull(routes)
      }
      remotes.push({ route, reservation })
    }

    const deliveries = [
      commitDelivery(
        (done) => bleDelivery.commit(localReservation, frame, done),
        () => bleDelivery.cancel(localReservation)
      ),
      ...remotes.map(({ reservation }) =>
        commitDelivery(
          (done) => commitPearSend(reservation, frame, done),
          () => cancelPearSend(reservation)
        )
      )
    ]
    const [local, ...remoteResults] = await Promise.all(deliveries)

    return {
      local,
      remoteRoutes: remotes.map(({ route }, index) => ({
        omaId: route.omaId,
        routeAck: remoteResults[index]
      }))
    }
  }
}

function commitDelivery(commit, cancel) {
  return new Promise((resolve) => {
    try {
      commit(resolve)
    } catch (error) {
      safeCancel(cancel)
      resolve({ ok: false, code: error.code || 'SEND_FAILED' })
    }
  })
}

function queueFull(routes) {
  return {
    local: { ok: false, code: 'QUEUE_FULL' },
    remoteRoutes: routes.map((route) => ({
      omaId: route.omaId,
      routeAck: { ok: false, code: 'QUEUE_FULL' }
    }))
  }
}

function safeCancel(cancel) {
  try {
    cancel()
  } catch {}
}

module.exports = { createPublisherWorldDelivery }
