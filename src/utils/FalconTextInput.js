import globalModule from 'global'

let managerPromise = null
let activeSession = null

function parseResult(input) {
  let result = input
  if (typeof result === 'string') {
    try {
      result = JSON.parse(result)
    } catch (error) {
      throw new Error('输入法返回了无效数据')
    }
  }
  if (result && result.data !== undefined) {
    if (typeof result.data === 'string') {
      try {
        result = JSON.parse(result.data)
      } catch (error) {
        throw new Error('输入法返回了无效数据')
      }
    } else if (result.data && typeof result.data === 'object') {
      result = result.data
    }
  }
  if (!result || typeof result !== 'object') {
    throw new Error('输入法返回数据格式不受支持')
  }
  return {
    uuid: String(result.uuid || result.editUuid || ''),
    confirmed: result.editConfirmed === true,
    value: result.editConfirmed === true
      ? (typeof result.value === 'string'
        ? result.value
        : (typeof result.text === 'string' ? result.text : null))
      : null
  }
}

export function normalizeTextEditResult(input) {
  return parseResult(input)
}

export function createGlobalManager(module) {
  const Global = module && module.Global
  if (typeof Global !== 'function') {
    throw new Error('当前 Falcon 运行时未提供 Global 输入法接口')
  }
  const instance = new Global()
  if (typeof instance.startTextEdit !== 'function'
    || typeof instance.closeTextEdit !== 'function'
    || !instance.textEditFinished
    || typeof instance.textEditFinished.on !== 'function'
    || typeof instance.textEditFinished.off !== 'function') {
    throw new Error('当前 Falcon Global 实例未提供完整的文本输入法接口')
  }
  return instance
}

async function getManager() {
  if (!managerPromise) {
    managerPromise = Promise.resolve().then(() => createGlobalManager(globalModule)).catch(error => {
      managerPromise = null
      throw error
    })
  }
  return managerPromise
}

function releaseSession(session, notify, value, error) {
  if (session.closed) return
  session.closed = true
  if (activeSession === session) activeSession = null

  let cleanupError = null
  try {
    session.event.off(session.handler)
  } catch (offError) {
    cleanupError = offError
  }
  try {
    if (session.uuid) session.manager.closeTextEdit(session.uuid)
  } catch (closeError) {
    cleanupError = cleanupError || closeError
  }

  if (notify) session.onComplete(value, error || cleanupError)
}

export async function beginTextEdit(options, onComplete) {
  const manager = await getManager()
  if (activeSession) releaseSession(activeSession, false)

  const event = manager.textEditFinished
  const session = {
    manager,
    event,
    handler: null,
    uuid: '',
    closed: false,
    onComplete: typeof onComplete === 'function' ? onComplete : function () {}
  }

  session.handler = input => {
    let result
    try {
      result = parseResult(input)
    } catch (error) {
      releaseSession(session, true, null, error)
      return
    }
    if (!session.uuid) return
    if (!result.uuid) {
      releaseSession(session, true, null, new Error('输入法结果缺少会话标识'))
      return
    }
    if (result.uuid !== session.uuid) return
    if (result.confirmed && result.value === null) {
      releaseSession(session, true, null, new Error('输入法确认结果中没有文本'))
      return
    }
    releaseSession(session, true, result.confirmed ? result.value : null, null)
  }

  event.on(session.handler)
  try {
    const uuid = manager.startTextEdit(JSON.stringify(options || {}))
    if (typeof uuid !== 'string' || !uuid) {
      throw new Error('无法启动 Falcon 输入法会话')
    }
    session.uuid = uuid
    if (session.closed) manager.closeTextEdit(uuid)
    else activeSession = session
  } catch (error) {
    if (!session.closed) event.off(session.handler)
    throw error
  }

  return {
    close() {
      releaseSession(session, false)
    }
  }
}
