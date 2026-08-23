const { test } = require('brittle')
const { allocateBleOperationId } = require('../lib/ble-operation-id')

test('BLE operation IDs wrap and skip active IDs', (t) => {
  const active = new Map([[1, true]])
  t.alike(allocateBleOperationId(0xffffffff, active), {
    operationId: 0xffffffff,
    nextOperationId: 1
  })
  t.alike(allocateBleOperationId(1, active), { operationId: 2, nextOperationId: 3 })
})
