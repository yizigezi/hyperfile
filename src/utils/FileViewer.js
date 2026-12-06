export const MAX_PREVIEW_BYTES = 131072
export const MAX_PREVIEW_LINES = 800
export const MAX_TREE_NODES = 5000
export const MAX_TREE_DEPTH = 64

const BASE64_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
const JS_KEYWORDS = new Set((
  'async await break case catch class const continue debugger default delete do else export extends ' +
  'finally for from function get if import in instanceof let new of return set static super switch ' +
  'this throw try typeof var void while with yield'
).split(/\s+/))
const SHELL_KEYWORDS = new Set((
  'case do done elif else esac fi for function if in select then time until while'
).split(/\s+/))

export function decodeBase64(value) {
  const input = String(value || '').replace(/[^A-Za-z0-9+/=]/g, '')
  const bytes = []
  let accumulator = 0
  let bits = 0
  for (let i = 0; i < input.length; i++) {
    const character = input.charAt(i)
    if (character === '=') break
    const digit = BASE64_CHARS.indexOf(character)
    if (digit < 0) continue
    accumulator = (accumulator << 6) | digit
    bits += 6
    if (bits >= 8) {
      bits -= 8
      bytes.push((accumulator >> bits) & 255)
    }
  }
  return bytes
}

export function encodeBase64(bytes) {
  let encoded = ''
  for (let i = 0; i < bytes.length; i += 3) {
    const first = bytes[i] & 255
    const hasSecond = i + 1 < bytes.length
    const hasThird = i + 2 < bytes.length
    const second = hasSecond ? bytes[i + 1] & 255 : 0
    const third = hasThird ? bytes[i + 2] & 255 : 0
    encoded += BASE64_CHARS.charAt(first >> 2)
      + BASE64_CHARS.charAt(((first & 3) << 4) | (second >> 4))
      + (hasSecond ? BASE64_CHARS.charAt(((second & 15) << 2) | (third >> 6)) : '=')
      + (hasThird ? BASE64_CHARS.charAt(third & 63) : '=')
  }
  return encoded
}

function encodeUtf8(value) {
  const text = String(value)
  const bytes = []
  for (let i = 0; i < text.length; i++) {
    let code = text.charCodeAt(i)
    if (code >= 0xd800 && code <= 0xdbff) {
      const next = text.charCodeAt(i + 1)
      if (next >= 0xdc00 && next <= 0xdfff) {
        code = 0x10000 + ((code - 0xd800) << 10) + (next - 0xdc00)
        i++
      } else {
        code = 0xfffd
      }
    } else if (code >= 0xdc00 && code <= 0xdfff) {
      code = 0xfffd
    }

    if (code < 0x80) bytes.push(code)
    else if (code < 0x800) {
      bytes.push(0xc0 | (code >> 6), 0x80 | (code & 0x3f))
    } else if (code < 0x10000) {
      bytes.push(0xe0 | (code >> 12), 0x80 | ((code >> 6) & 0x3f), 0x80 | (code & 0x3f))
    } else {
      bytes.push(
        0xf0 | (code >> 18),
        0x80 | ((code >> 12) & 0x3f),
        0x80 | ((code >> 6) & 0x3f),
        0x80 | (code & 0x3f)
      )
    }
  }
  return bytes
}

export function normalizeFileBytes(value) {
  if (typeof value === 'string') return encodeUtf8(value)
  if (value == null) return []
  if (typeof ArrayBuffer !== 'undefined' && value instanceof ArrayBuffer) {
    return Array.prototype.slice.call(new Uint8Array(value))
  }
  if (typeof ArrayBuffer !== 'undefined' && ArrayBuffer.isView
    && ArrayBuffer.isView(value)) {
    return Array.prototype.slice.call(
      new Uint8Array(value.buffer, value.byteOffset, value.byteLength)
    )
  }
  if (Array.isArray(value)) return value.map(byte => Number(byte) & 255)
  if (value.data !== undefined) return normalizeFileBytes(value.data)
  if (typeof value.toString === 'function') {
    const text = value.toString('utf8')
    if (typeof text === 'string' && text !== '[object Object]') return encodeUtf8(text)
  }
  throw new Error('文件读取结果格式不受支持')
}

export function decodeUtf8(bytes) {
  let output = ''
  for (let i = 0; i < bytes.length;) {
    const first = bytes[i] & 255
    if (first < 0x80) {
      output += String.fromCharCode(first)
      i++
      continue
    }
    if (first >= 0xc2 && first <= 0xdf && i + 1 < bytes.length) {
      const second = bytes[i + 1] & 255
      if ((second & 0xc0) === 0x80) {
        output += String.fromCharCode(((first & 0x1f) << 6) | (second & 0x3f))
        i += 2
        continue
      }
    } else if (first >= 0xe0 && first <= 0xef && i + 2 < bytes.length) {
      const second = bytes[i + 1] & 255
      const third = bytes[i + 2] & 255
      if ((second & 0xc0) === 0x80 && (third & 0xc0) === 0x80
        && !(first === 0xe0 && second < 0xa0)
        && !(first === 0xed && second >= 0xa0)) {
        const code = ((first & 0x0f) << 12) | ((second & 0x3f) << 6) | (third & 0x3f)
        output += String.fromCharCode(code)
        i += 3
        continue
      }
    } else if (first >= 0xf0 && first <= 0xf4 && i + 3 < bytes.length) {
      const second = bytes[i + 1] & 255
      const third = bytes[i + 2] & 255
      const fourth = bytes[i + 3] & 255
      if ((second & 0xc0) === 0x80 && (third & 0xc0) === 0x80
        && (fourth & 0xc0) === 0x80
        && !(first === 0xf0 && second < 0x90)
        && !(first === 0xf4 && second >= 0x90)) {
        const code = ((first & 7) << 18) | ((second & 0x3f) << 12)
          | ((third & 0x3f) << 6) | (fourth & 0x3f)
        const adjusted = code - 0x10000
        output += String.fromCharCode(0xd800 + (adjusted >> 10), 0xdc00 + (adjusted & 0x3ff))
        i += 4
        continue
      }
    }
    output += '\ufffd'
    i++
  }
  return output
}

export function isLikelyBinary(bytes) {
  const length = Math.min(bytes.length, 8192)
  let controls = 0
  for (let i = 0; i < length; i++) {
    const byte = bytes[i] & 255
    if (byte === 0) return true
    if ((byte < 32 && byte !== 9 && byte !== 10 && byte !== 12 && byte !== 13)
      || byte === 127) controls++
  }
  return length > 0 && controls / length > 0.02
}

export function makeHexPreview(bytes, limit = 512) {
  const lines = []
  const end = Math.min(bytes.length, limit)
  for (let offset = 0; offset < end; offset += 16) {
    const values = []
    const lineEnd = Math.min(offset + 16, end)
    for (let i = offset; i < lineEnd; i++) {
      values.push((bytes[i] & 255).toString(16).padStart(2, '0').toUpperCase())
    }
    lines.push(offset.toString(16).padStart(8, '0') + '  ' + values.join(' '))
  }
  return lines
}

export function limitPreviewBytes(bytes, limit = MAX_PREVIEW_BYTES) {
  return {
    bytes: bytes.slice(0, limit),
    truncated: bytes.length > limit
  }
}

export function languageForExtension(extension) {
  const ext = String(extension || '').toUpperCase()
  if (['JS', 'MJS', 'CJS', 'TS', 'JSX', 'TSX'].indexOf(ext) >= 0) return 'javascript'
  if (['SH', 'BASH', 'ZSH'].indexOf(ext) >= 0) return 'shell'
  if (ext === 'JSON' || ext === 'JSONC') return 'json'
  if (['XML', 'HTML', 'HTM', 'XHTML', 'SVG'].indexOf(ext) >= 0) return 'xml'
  return 'plain'
}

function isWordCharacter(character) {
  return /[A-Za-z0-9_$-]/.test(character)
}

function numberAt(source, index) {
  const match = source.slice(index).match(/^(?:0[xX][0-9a-fA-F]+|0[bB][01]+|(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?)/)
  return match ? match[0] : ''
}

export function highlightSource(source, language, maxLines = MAX_PREVIEW_LINES) {
  const text = String(source || '')
  const lines = [[]]
  let index = 0
  let tokenCount = 0
  let truncated = false
  let blockComment = false
  let quoteState = ''
  let insideXmlTag = false
  let xmlTagNameExpected = false

  function pushToken(value, kind) {
    if (!value) return
    const line = lines[lines.length - 1]
    const last = line[line.length - 1]
    if (last && last.kind === kind) last.text += value
    else {
      line.push({ text: value, kind })
      tokenCount++
    }
  }

  function emit(value, kind) {
    let start = 0
    for (let i = 0; i < value.length; i++) {
      const character = value.charAt(i)
      if (character !== '\n' && character !== '\r') continue
      pushToken(value.slice(start, i), kind)
      if (character === '\r' && value.charAt(i + 1) === '\n') i++
      if (lines.length >= maxLines) {
        truncated = true
        return false
      }
      lines.push([])
      start = i + 1
    }
    pushToken(value.slice(start), kind)
    return true
  }

  while (index < text.length) {
    if (lines.length >= maxLines) {
      truncated = true
      break
    }
    if (tokenCount >= 5000) {
      truncated = true
      break
    }
    const character = text.charAt(index)
    const next = text.charAt(index + 1)

    if (character === '\r' || character === '\n') {
      const newlineLength = character === '\r' && text.charAt(index + 1) === '\n' ? 2 : 1
      if (!emit(text.slice(index, index + newlineLength), 'plain')) break
      index += newlineLength
      continue
    }

    if (language === 'xml') {
      if (text.slice(index, index + 4) === '<!--') {
        const end = text.indexOf('-->', index + 4)
        const stop = end < 0 ? text.length : end + 3
        if (!emit(text.slice(index, stop), 'comment')) break
        index = stop
        continue
      }
      if (text.slice(index, index + 2) === '<?') {
        const end = text.indexOf('?>', index + 2)
        const stop = end < 0 ? text.length : end + 2
        if (!emit(text.slice(index, stop), 'keyword')) break
        index = stop
        continue
      }
      if (character === '<' || character === '>' || text.slice(index, index + 2) === '/>') {
        const delimiter = text.slice(index, index + 2) === '/>' ? '/>' : character
        if (!emit(delimiter, 'punctuation')) break
        index += delimiter.length
        if (delimiter === '<') {
          insideXmlTag = true
          xmlTagNameExpected = true
        } else if (delimiter === '>' || delimiter === '/>') {
          insideXmlTag = false
          xmlTagNameExpected = false
        }
        continue
      }
      if (character === '"' || character === "'") {
        const quote = character
        let stop = index + 1
        while (stop < text.length && text.charAt(stop) !== quote) stop++
        if (stop < text.length) stop++
        if (!emit(text.slice(index, stop), 'string')) break
        index = stop
        continue
      }
      if (/[A-Za-z_:/.-]/.test(character)) {
        let stop = index + 1
        while (stop < text.length && /[A-Za-z0-9_:.\/-]/.test(text.charAt(stop))) stop++
        const kind = insideXmlTag
          ? (xmlTagNameExpected ? 'tag' : 'attribute')
          : 'plain'
        if (!emit(text.slice(index, stop), kind)) break
        if (insideXmlTag && xmlTagNameExpected) xmlTagNameExpected = false
        index = stop
        continue
      }
    } else {
      if (blockComment) {
        const end = text.indexOf('*/', index)
        const stop = end < 0 ? text.length : end + 2
        if (!emit(text.slice(index, stop), 'comment')) break
        blockComment = end < 0
        index = stop
        continue
      }
      if (quoteState) {
        let stop = index
        while (stop < text.length) {
          const current = text.charAt(stop)
          if (current === '\\') {
            stop += 2
            continue
          }
          stop++
          if (current === quoteState) {
            quoteState = ''
            break
          }
          if (current === '\n' && quoteState !== '`') {
            quoteState = ''
            break
          }
        }
        if (!emit(text.slice(index, stop), 'string')) break
        index = stop
        continue
      }
      const shellComment = language === 'shell' && character === '#'
      const lineComment = language !== 'shell' && character === '/' && next === '/'
      if (shellComment || lineComment) {
        let stop = index
        while (stop < text.length && text.charAt(stop) !== '\n' && text.charAt(stop) !== '\r') stop++
        if (!emit(text.slice(index, stop), 'comment')) break
        index = stop
        continue
      }
      if (language !== 'shell' && character === '/' && next === '*') {
        const end = text.indexOf('*/', index + 2)
        const stop = end < 0 ? text.length : end + 2
        if (!emit(text.slice(index, stop), 'comment')) break
        blockComment = end < 0
        index = stop
        continue
      }
      if (character === '"' || character === "'" || (character === '`' && language === 'javascript')) {
        quoteState = character
        let stop = index + 1
        while (stop < text.length) {
          const current = text.charAt(stop)
          if (current === '\\') {
            stop += 2
            continue
          }
          stop++
          if (current === quoteState) {
            quoteState = ''
            break
          }
          if ((current === '\n' || current === '\r') && quoteState !== '`') {
            quoteState = ''
            break
          }
        }
        if (!emit(text.slice(index, stop), 'string')) break
        index = stop
        continue
      }
      const number = numberAt(text, index)
      if (number) {
        if (!emit(number, 'number')) break
        index += number.length
        continue
      }
      if (/[A-Za-z_$]/.test(character)) {
        let stop = index + 1
        while (stop < text.length && /[A-Za-z0-9_$-]/.test(text.charAt(stop))) stop++
        const word = text.slice(index, stop)
        let kind = 'plain'
        if ((language === 'javascript' && JS_KEYWORDS.has(word))
          || (language === 'shell' && SHELL_KEYWORDS.has(word))
          || (language === 'json' && ['true', 'false', 'null'].indexOf(word) >= 0)) kind = 'keyword'
        if (!emit(word, kind)) break
        index = stop
        continue
      }
    }

    if (isWordCharacter(character)) {
      let stop = index + 1
      while (stop < text.length && isWordCharacter(text.charAt(stop))) stop++
      if (!emit(text.slice(index, stop), language === 'xml' ? 'attribute' : 'plain')) break
      index = stop
      continue
    }
    if (!emit(character, /[{}[\]();,.=:]/.test(character) ? 'punctuation' : 'plain')) break
    index++
  }

  return { lines, truncated }
}

function wrapTokens(tokens, maxCharacters) {
  const rows = []
  let current = []
  let length = 0
  for (let i = 0; i < tokens.length; i++) {
    let remaining = tokens[i].text
    while (remaining.length) {
      const available = maxCharacters - length
      if (available <= 0) {
        rows.push(current)
        current = []
        length = 0
        continue
      }
      let take = Math.min(available, remaining.length)
      if (take < remaining.length && take > 0) {
        const lastCode = remaining.charCodeAt(take - 1)
        if (lastCode >= 0xd800 && lastCode <= 0xdbff) take--
      }
      if (take <= 0) take = Math.min(2, remaining.length)
      const value = remaining.slice(0, take)
      current.push({
        text: value,
        displayText: value.replace(/ /g, '\u00a0').replace(/\t/g, '\u00a0\u00a0\u00a0\u00a0'),
        kind: tokens[i].kind
      })
      length += take
      remaining = remaining.slice(take)
    }
  }
  if (current.length || rows.length === 0) rows.push(current)
  return rows
}

export function makeSourceRows(source, language, maxRows = MAX_PREVIEW_LINES, maxCharacters = 64) {
  const highlighted = highlightSource(source, language, maxRows)
  const rows = []
  let lineNumber = 1
  let truncated = highlighted.truncated
  for (let i = 0; i < highlighted.lines.length; i++) {
    const wrapped = wrapTokens(highlighted.lines[i], maxCharacters)
    for (let j = 0; j < wrapped.length; j++) {
      if (rows.length >= maxRows) {
        truncated = true
        break
      }
      rows.push({
        number: j === 0 ? lineNumber : '',
        tokens: wrapped[j]
      })
    }
    lineNumber++
    if (rows.length >= maxRows) {
      if (i < highlighted.lines.length - 1 || wrapped.length > 1) truncated = true
      break
    }
  }
  return { rows, truncated }
}

function summaryForJson(value) {
  if (value === null) return 'null'
  if (typeof value === 'string') return JSON.stringify(value.length > 160 ? value.slice(0, 157) + '...' : value)
  if (typeof value === 'number' || typeof value === 'boolean') return String(value)
  if (Array.isArray(value)) return '[' + value.length + ']'
  return '{' + Object.keys(value).length + '}'
}

function boundedLabel(value) {
  const label = String(value)
  return label.length > 160 ? label.slice(0, 157) + '...' : label
}

export function parseJsonTree(source) {
  const parsed = JSON.parse(String(source || ''))
  let count = 0
  function build(name, value, path, depth) {
    count++
    if (count > MAX_TREE_NODES) throw new Error('JSON 项目过多，无法展开')
    if (depth > MAX_TREE_DEPTH) throw new Error('JSON 嵌套过深，无法展开')
    const node = { id: path, name: boundedLabel(name), summary: summaryForJson(value), children: [] }
    if (value !== null && typeof value === 'object') {
      const keys = Array.isArray(value) ? value.map((item, index) => String(index)) : Object.keys(value)
      for (let i = 0; i < keys.length; i++) {
        const key = keys[i]
        node.children.push(build(
          Array.isArray(value) ? '[' + key + ']' : key,
          value[key],
          path + '.' + i,
          depth + 1
        ))
      }
    }
    return node
  }
  return [build('根', parsed, '0', 0)]
}

function tagEnd(source, start) {
  let quote = ''
  for (let i = start; i < source.length; i++) {
    const character = source.charAt(i)
    if (quote) {
      if (character === quote) quote = ''
    } else if (character === '"' || character === "'") quote = character
    else if (character === '>') return i
  }
  return -1
}

export function parseXmlTree(source) {
  const text = String(source || '')
  const roots = []
  const stack = []
  let count = 0

  function addNode(node) {
    count++
    if (count > MAX_TREE_NODES) throw new Error('XML 项目过多，无法展开')
    const parent = stack.length ? stack[stack.length - 1] : null
    if (parent) parent.children.push(node)
    else roots.push(node)
  }

  function addText(value) {
    const normalized = value.replace(/\s+/g, ' ').trim()
    if (normalized) {
      addNode({
        id: (stack.length ? stack[stack.length - 1].id : 'root') + '.text' + count,
        name: '#文本',
        summary: normalized.length > 180 ? normalized.slice(0, 177) + '...' : normalized,
        children: []
      })
    }
  }

  let index = 0
  while (index < text.length) {
    const open = text.indexOf('<', index)
    if (open < 0) {
      addText(text.slice(index))
      break
    }
    if (open > index) addText(text.slice(index, open))
    if (text.slice(open, open + 4) === '<!--') {
      const end = text.indexOf('-->', open + 4)
      if (end < 0) throw new Error('XML 注释未闭合')
      index = end + 3
      continue
    }
    if (text.slice(open, open + 9) === '<![CDATA[') {
      const end = text.indexOf(']]>', open + 9)
      if (end < 0) throw new Error('XML CDATA 未闭合')
      addText(text.slice(open + 9, end))
      index = end + 3
      continue
    }
    const end = tagEnd(text, open + 1)
    if (end < 0) throw new Error('XML 标签未闭合')
    const raw = text.slice(open, end + 1)
    if (/^<\?/.test(raw) || /^<!DOCTYPE\b/i.test(raw) || /^<![A-Z]/.test(raw)) {
      index = end + 1
      continue
    }
    const closing = raw.match(/^<\/\s*([A-Za-z_][\w:.-]*)\s*>$/)
    if (closing) {
      const node = stack.pop()
      if (!node || node.name !== closing[1]) throw new Error('XML 标签不匹配：' + closing[1])
      index = end + 1
      continue
    }
    const opening = raw.match(/^<\s*([A-Za-z_][\w:.-]*)([\s\S]*?)\/?>$/)
    if (!opening) throw new Error('无法识别 XML 标签')
    const name = opening[1]
    const attributes = opening[2].replace(/\/\s*$/, '').trim()
    const node = {
      id: (stack.length ? stack[stack.length - 1].id : 'root') + '.' + count,
      name: boundedLabel(name),
      summary: attributes.length > 180 ? attributes.slice(0, 177) + '...' : attributes,
      children: []
    }
    addNode(node)
    if (!/\/\s*>$/.test(raw)) {
      if (stack.length >= MAX_TREE_DEPTH) throw new Error('XML 嵌套过深，无法展开')
      stack.push(node)
    }
    index = end + 1
  }
  if (stack.length) throw new Error('XML 标签未闭合：' + stack[stack.length - 1].name)
  if (roots.length !== 1) throw new Error('XML 必须包含一个根节点')
  return roots
}

export function flattenTree(roots, expandedIds, maxRows = 1000) {
  const rows = []
  function visit(nodes, depth) {
    for (let i = 0; i < nodes.length; i++) {
      if (rows.length >= maxRows) return
      const node = nodes[i]
      const expanded = expandedIds.indexOf(node.id) >= 0
      rows.push({
        id: node.id,
        name: node.name,
        summary: node.summary,
        depth,
        hasChildren: node.children.length > 0,
        expanded
      })
      if (expanded && node.children.length) visit(node.children, depth + 1)
    }
  }
  visit(roots || [], 0)
  return rows
}

export function scaleImagePercent(zoom) {
  const value = Number(zoom)
  const clamped = Math.max(0.5, Math.min(3, isFinite(value) ? value : 1))
  return Math.round(clamped * 100) + '%'
}
