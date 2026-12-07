import test from 'node:test'
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'

const rawSource = await readFile(new URL('../src/utils/FalconTextInput.js', import.meta.url), 'utf8')
const source = rawSource.replace("import globalModule from 'global'", 'const globalModule = {}')
const TextInput = await import('data:text/javascript;base64,' + Buffer.from(source).toString('base64'))

test('normalizes the firmware callback object used by PenBili', () => {
  assert.deepEqual(TextInput.normalizeTextEditResult({
    text: '中文输入',
    cursorIndex: 4,
    editConfirmed: true
  }), {
    uuid: '',
    confirmed: true,
    value: '中文输入'
  })
})

test('normalizes wrapped and serialized callback payloads', () => {
  assert.equal(TextInput.normalizeTextEditResult({
    data: JSON.stringify({ editConfirmed: true, text: '书名' })
  }).value, '书名')
  assert.equal(TextInput.normalizeTextEditResult(
    JSON.stringify({ uuid: 'session-1', editConfirmed: true, value: '文件名' })
  ).value, '文件名')
})

test('discards canceled input and ignores malformed serialized payloads', () => {
  assert.equal(TextInput.normalizeTextEditResult({
    editCanceled: true,
    text: 'discarded'
  }).value, null)
  assert.equal(TextInput.normalizeTextEditResult('{bad').confirmed, false)
})

test('creates the Falcon manager from the Global class export', () => {
  const event = { on() {}, off() {} }
  class Global {
    constructor() {
      this.startTextEdit = function () {}
      this.closeTextEdit = function () {}
      this.textEditFinished = event
    }
  }
  const manager = TextInput.createGlobalManager({ Global })
  assert.ok(manager instanceof Global)
  assert.equal(manager.textEditFinished, event)
  assert.throws(() => TextInput.createGlobalManager({}), /Global 输入法接口/)
})
