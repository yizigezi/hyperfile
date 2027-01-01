/**
 * ReaderSession —— 阅读目标与持久化默认阅读设置。
 */
import { fs } from './FileSystem/FileSystem.js'
import { withTimeout } from './async.js'

let current = { path: '', name: '', book: null }
const DEFAULT_SETTINGS = { fontSize: 17, lineHeight: 1.55, swipeDirection: 'horizontal', textEncoding: 'auto' }
let settings = { fontSize: DEFAULT_SETTINGS.fontSize, lineHeight: DEFAULT_SETTINGS.lineHeight, swipeDirection: DEFAULT_SETTINGS.swipeDirection, textEncoding: DEFAULT_SETTINGS.textEncoding }
const SETTINGS_DIR = '/userdisk/HyperApps_Root/config/org.coratech.readerex.haasui'
const SETTINGS_FILE = SETTINGS_DIR + '/reader-settings.json'
let settingsLoaded = false
let settingsWriteQueue = Promise.resolve()

export function setReaderTarget(path, name, book) {
  current = { path: path || '', name: name || '', book: book || null }
}

export function getReaderTarget() {
  return current
}

export function getReaderSettings() {
  return { fontSize: settings.fontSize, lineHeight: settings.lineHeight, swipeDirection: settings.swipeDirection, textEncoding: settings.textEncoding }
}

export async function loadReaderSettings() {
  if (settingsLoaded) return getReaderSettings()
  try {
    let raw = ''
    try {
      raw = await withTimeout(fs.readFile(SETTINGS_FILE), 3000, '阅读设置读取')
    } catch (currentError) {
      const legacyPath = '/userdisk/HyperFile_Data/reader-settings.json'
      raw = await withTimeout(fs.readFile(legacyPath), 3000, '旧阅读设置迁移')
      await fs.mkdir(SETTINGS_DIR)
      await fs.writeFile(SETTINGS_FILE, String(raw || '{}'))
    }
    const saved = JSON.parse(String(raw || ''))
    if (Number.isFinite(Number(saved.fontSize))) settings.fontSize = Math.max(12, Math.min(32, Number(saved.fontSize)))
    if (Number.isFinite(Number(saved.lineHeight))) settings.lineHeight = Math.max(1.2, Math.min(2.2, Number(saved.lineHeight)))
    if (saved.swipeDirection === 'vertical' || saved.swipeDirection === 'horizontal') settings.swipeDirection = saved.swipeDirection
    if (saved.textEncoding === 'auto' || saved.textEncoding === 'utf8' || saved.textEncoding === 'gbk') settings.textEncoding = saved.textEncoding
    settingsLoaded = true
  } catch (e) {
    // 文件不存在或读取失败：保持默认值；不缓存失败结果，下次调用可重试
  }
  return getReaderSettings()
}

export function setReaderSettings(patch) {
  if (patch && typeof patch.fontSize === 'number') settings.fontSize = Math.max(12, Math.min(32, patch.fontSize))
  if (patch && typeof patch.lineHeight === 'number') settings.lineHeight = Math.max(1.2, Math.min(2.2, patch.lineHeight))
  if (patch && (patch.swipeDirection === 'vertical' || patch.swipeDirection === 'horizontal')) settings.swipeDirection = patch.swipeDirection
  if (patch && (patch.textEncoding === 'auto' || patch.textEncoding === 'utf8' || patch.textEncoding === 'gbk')) settings.textEncoding = patch.textEncoding
  settingsLoaded = true
  const snapshot = getReaderSettings()
  settingsWriteQueue = settingsWriteQueue
    .then(() => fs.mkdir(SETTINGS_DIR))
    .then(() => fs.writeFile(SETTINGS_FILE, JSON.stringify(snapshot)))
    .catch(e => console.log('[HyperFile Reader] 保存阅读设置失败:', e))
  return snapshot
}
