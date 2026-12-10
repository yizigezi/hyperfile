import { fs } from './FileSystem/FileSystem.js'

const FILE = '/userdisk/HyperApps_Root/storage/notifications.json'
let sequence = 0

async function readAll() {
  try {
    const raw = await fs.readFile(FILE)
    const value = JSON.parse(String(raw || '[]'))
    return Array.isArray(value) ? value : []
  } catch (e) {
    return []
  }
}

async function writeAll(items) {
  await fs.mkdir('/userdisk/HyperApps_Root/storage')
  await fs.writeFile(FILE, JSON.stringify(items))
}

function makeId() {
  sequence += 1
  return 'notice-' + Date.now() + '-' + sequence
}

// Public notification API: addNotification, updateNotification,
// completeNotification, getNotifications, removeNotification, clearCompletedNotifications.
export async function addNotification(input) {
  const item = Object.assign({
    id: makeId(),
    title: '通知',
    message: '',
    progress: -1,
    status: 'active',
    createdAt: Date.now(),
    updatedAt: Date.now()
  }, input || {})
  const items = await readAll()
  items.unshift(item)
  await writeAll(items.slice(0, 100))
  return item.id
}

export async function updateNotification(id, patch) {
  const items = await readAll()
  const index = items.findIndex(item => item.id === id)
  if (index < 0) return false
  items[index] = Object.assign({}, items[index], patch || {}, { updatedAt: Date.now() })
  await writeAll(items)
  return true
}

export async function completeNotification(id, message, failed) {
  return updateNotification(id, {
    message: message || (failed ? '任务失败' : '已完成'),
    progress: failed ? -1 : 100,
    status: failed ? 'failed' : 'completed'
  })
}

export async function getNotifications() {
  return readAll()
}

export async function removeNotification(id) {
  const items = await readAll()
  await writeAll(items.filter(item => item.id !== id))
}

export async function clearCompletedNotifications() {
  const items = await readAll()
  await writeAll(items.filter(item => item.status === 'active'))
}
