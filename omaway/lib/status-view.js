function createStatusView(onStatus) {
  let last = null
  return {
    publish(status) {
      const encoded = JSON.stringify(status)
      if (encoded === last) return false
      last = encoded
      onStatus({ ...status })
      return true
    },
    latest() {
      return last === null ? null : JSON.parse(last)
    }
  }
}

function formatStatus(status) {
  return `role=${status.role} world=${status.worldKey} selectedOma=${status.selectedOma} connectedOma=${status.connectedOma} ble=${status.ble} updater=${status.updater} worldState=${status.world} worldPeers=${status.worldPeers} pendingInteractions=${status.pendingInteractions} version=${status.version}`
}

module.exports = { createStatusView, formatStatus }
