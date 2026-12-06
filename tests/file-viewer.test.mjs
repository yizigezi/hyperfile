import test from 'node:test'
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'

const source = await readFile(new URL('../src/utils/FileViewer.js', import.meta.url), 'utf8')
const FileViewer = await import('data:text/javascript;base64,' + Buffer.from(source).toString('base64'))
const {
  decodeBase64,
  decodeUtf8,
  encodeBase64,
  flattenTree,
  highlightSource,
  isLikelyBinary,
  languageForExtension,
  limitPreviewBytes,
  makeHexPreview,
  makeSourceRows,
  normalizeFileBytes,
  parseJsonTree,
  parseXmlTree,
  scaleImagePercent
} = FileViewer

test('decodes wrapped base64 and UTF-8 without losing multibyte characters', () => {
  const bytes = decodeBase64('5L2g\n5aW9')
  assert.equal(decodeUtf8(bytes), '你好')
})

test('normalizes fs text and binary results without losing UTF-8 data', () => {
  const text = '你好 🌱'
  assert.equal(decodeUtf8(normalizeFileBytes(text)), text)
  const bytes = [0, 1, 2, 127, 128, 254, 255]
  assert.deepEqual(decodeBase64(encodeBase64(bytes)), bytes)
  assert.deepEqual(normalizeFileBytes(Uint8Array.from(bytes)), bytes)
})

test('classifies binary data and renders a bounded hexadecimal preview', () => {
  assert.equal(isLikelyBinary([65, 66, 0, 67]), true)
  assert.equal(isLikelyBinary([65, 66, 10, 67]), false)
  assert.deepEqual(makeHexPreview([0, 15, 255]), ['00000000  00 0F FF'])
})

test('limits file previews and reports when content was truncated', () => {
  const input = new Array(131073).fill(65)
  const preview = limitPreviewBytes(input)
  assert.equal(preview.bytes.length, 131072)
  assert.equal(preview.truncated, true)
  assert.equal(limitPreviewBytes([65]).truncated, false)
})

test('chooses syntax highlighting for requested file extensions', () => {
  assert.equal(languageForExtension('JS'), 'javascript')
  assert.equal(languageForExtension('sh'), 'shell')
  assert.equal(languageForExtension('json'), 'json')
  assert.equal(languageForExtension('xml'), 'xml')
  assert.equal(languageForExtension('bin'), 'plain')
})

test('highlights code tokens while preserving source text and bounds rendered rows', () => {
  const source = 'const value = "ok"; // note\n'
  const result = highlightSource(source, 'javascript')
  assert.equal(result.lines.map(line => line.map(token => token.text).join('')).join('\n'), source)
  assert.ok(result.lines[0].some(token => token.kind === 'keyword' && token.text === 'const'))
  assert.ok(result.lines[0].some(token => token.kind === 'string' && token.text === '"ok"'))
  assert.ok(result.lines[0].some(token => token.kind === 'comment' && token.text === '// note'))
  assert.equal(makeSourceRows('a\nb\nc', 'plain', 2).truncated, true)
  assert.ok(makeSourceRows('  indented', 'plain').rows[0].tokens[0].displayText.startsWith('\u00a0\u00a0'))
})

test('highlights shell comments and JSON literals', () => {
  const shell = highlightSource('# heading\nif true; then echo "ok"; fi', 'shell').lines
  assert.ok(shell[0].some(token => token.kind === 'comment'))
  assert.ok(shell[1].some(token => token.kind === 'keyword' && token.text === 'if'))
  const json = highlightSource('{"ok": true, "count": 2}', 'json').lines[0]
  assert.ok(json.some(token => token.kind === 'keyword' && token.text === 'true'))
  assert.ok(json.some(token => token.kind === 'number' && token.text === '2'))
})

test('builds a collapsible JSON tree and rejects malformed JSON', () => {
  const tree = parseJsonTree('{"name":"HyperFile","items":[1,true]}')
  assert.equal(tree[0].name, '根')
  const rows = flattenTree(tree, ['0'])
  assert.deepEqual(rows.map(row => row.name), ['根', 'name', 'items'])
  const ambiguousKeys = parseJsonTree('{"a.b":1,"a":{"b":2}}')
  assert.notEqual(ambiguousKeys[0].children[0].id, ambiguousKeys[0].children[1].children[0].id)
  const longKey = 'x'.repeat(200)
  assert.equal(parseJsonTree('{"' + longKey + '":1}')[0].children[0].name.length, 160)
  assert.throws(() => parseJsonTree('{"broken":'), SyntaxError)
})

test('builds a collapsible XML tree and rejects mismatched tags', () => {
  const tree = parseXmlTree('<?xml version="1.0"?><root><item id="1">ok</item></root>')
  assert.equal(tree[0].name, 'root')
  const rows = flattenTree(tree, [tree[0].id, tree[0].children[0].id])
  assert.deepEqual(rows.map(row => row.name), ['root', 'item', '#文本'])
  const tokens = highlightSource('<root id="x"></root>', 'xml').lines[0]
  assert.ok(tokens.some(token => token.kind === 'tag' && token.text === 'root'))
  assert.ok(tokens.some(token => token.kind === 'attribute' && token.text === 'id'))
  assert.throws(() => parseXmlTree('<root><item></root>'), /不匹配/)
})

test('keeps zoom within readable bounds and reset scale', () => {
  assert.equal(scaleImagePercent(1), '100%')
  assert.equal(scaleImagePercent(0.1), '50%')
  assert.equal(scaleImagePercent(5), '300%')
})
