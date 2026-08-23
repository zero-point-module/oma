const MAX_OPERATION_ID = 0xffffffff

function advanceBleOperationId(operationId) {
  return operationId === MAX_OPERATION_ID ? 1 : operationId + 1
}

function allocateBleOperationId(nextOperationId, activeOperations) {
  let operationId = nextOperationId
  do {
    if (!activeOperations.has(operationId)) {
      return { operationId, nextOperationId: advanceBleOperationId(operationId) }
    }
    operationId = advanceBleOperationId(operationId)
  } while (operationId !== nextOperationId)
  throw new Error('no BLE operation IDs are available')
}

module.exports = { allocateBleOperationId }
