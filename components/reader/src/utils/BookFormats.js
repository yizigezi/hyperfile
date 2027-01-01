/*
 * BookFormats: native asynchronous EPUB extraction and JS UMD parsing.
 * Pagination remains on the existing native adapter.
 */

import { readBinary, readBookSource } from './BookBinary.js'

const MAX_ARCHIVE_BYTES = 64 * 1024 * 1024
const MAX_ENTRY_BYTES = 32 * 1024 * 1024
const MAX_BOOK_TEXT_CHARS = 8 * 1024 * 1024

function bytesOf(value) {
  if (value instanceof Uint8Array) return value
  if (value instanceof ArrayBuffer) return new Uint8Array(value)
  if (ArrayBuffer.isView(value)) return new Uint8Array(value.buffer, value.byteOffset, value.byteLength)
  throw new Error('原生文件接口没有返回二进制数据')
}

function u16(b, p) { return b[p] | (b[p + 1] << 8) }
function u32(b, p) { return (b[p] | (b[p + 1] << 8) | (b[p + 2] << 16) | (b[p + 3] << 24)) >>> 0 }

function decodeUtf8(bytes) {
  // QuickJS on the pen is memory-constrained. Avoid repeated string concatenation
  // per byte (which becomes extremely expensive for multi-megabyte XHTML files).
  const chunks = []
  let units = []
  const flush = () => {
    if (units.length) {
      chunks.push(String.fromCharCode.apply(null, units))
      units = []
    }
  }
  for (let i = 0; i < bytes.length;) {
    const a = bytes[i++]
    let cp
    if (a < 0x80) cp = a
    else if ((a & 0xe0) === 0xc0 && i < bytes.length) cp = ((a & 31) << 6) | (bytes[i++] & 63)
    else if ((a & 0xf0) === 0xe0 && i + 1 < bytes.length) cp = ((a & 15) << 12) | ((bytes[i++] & 63) << 6) | (bytes[i++] & 63)
    else if ((a & 0xf8) === 0xf0 && i + 2 < bytes.length) {
      cp = ((a & 7) << 18) | ((bytes[i++] & 63) << 12) | ((bytes[i++] & 63) << 6) | (bytes[i++] & 63)
    } else cp = 0xfffd
    if (cp <= 0xffff) units.push(cp)
    else {
      cp -= 0x10000
      units.push(0xd800 + (cp >> 10), 0xdc00 + (cp & 1023))
    }
    if (units.length >= 4096) flush()
  }
  flush()
  return chunks.join('')
}

function isValidUtf8(bytes) {
  for (let i = 0; i < bytes.length;) {
    const a = bytes[i++]
    if (a < 0x80) continue
    if (a >= 0xc2 && a <= 0xdf) {
      if (i >= bytes.length || (bytes[i++] & 0xc0) !== 0x80) return false
      continue
    }
    if (a >= 0xe0 && a <= 0xef) {
      if (i + 1 >= bytes.length) return false
      const b = bytes[i++], c = bytes[i++]
      if ((b & 0xc0) !== 0x80 || (c & 0xc0) !== 0x80) return false
      if (a === 0xe0 && b < 0xa0) return false
      if (a === 0xed && b >= 0xa0) return false
      continue
    }
    if (a >= 0xf0 && a <= 0xf4) {
      if (i + 2 >= bytes.length) return false
      const b = bytes[i++], c = bytes[i++], d = bytes[i++]
      if ((b & 0xc0) !== 0x80 || (c & 0xc0) !== 0x80 || (d & 0xc0) !== 0x80) return false
      if (a === 0xf0 && b < 0x90) return false
      if (a === 0xf4 && b >= 0x90) return false
      continue
    }
    return false
  }
  return true
}

async function decodePlainText(bytes, originalBuffer, encoding) {
  if (bytes.length >= 3 && bytes[0] === 0xef && bytes[1] === 0xbb && bytes[2] === 0xbf) {
    return decodeUtf8(bytes.subarray(3))
  }
  if (bytes.length >= 2 && bytes[0] === 0xff && bytes[1] === 0xfe) {
    return decodeUtf16LE(bytes.subarray(2))
  }
  if (encoding !== 'gbk' && (encoding === 'utf8' || isValidUtf8(bytes))) return decodeUtf8(bytes)
  const native = await import('reader_native').then(m => m.default || m)
  if (!native || typeof native.decodeGbk !== 'function') {
    throw new Error('文本不是有效 UTF-8，且当前原生模块不支持 GBK 解码，请更新阅读器组件')
  }
  return native.decodeGbk(originalBuffer)
}

function decodeUtf16LE(bytes) {
  // Convert in bounded chunks so large UMD books do not build a string one
  // code unit at a time. Preserve surrogate pairs as their original units.
  const chunks = []
  let units = []
  for (let i = 0; i + 1 < bytes.length; i += 2) {
    units.push(bytes[i] | (bytes[i + 1] << 8))
    if (units.length >= 4096) {
      chunks.push(String.fromCharCode.apply(null, units))
      units = []
    }
  }
  if (units.length) chunks.push(String.fromCharCode.apply(null, units))
  return chunks.join('').replace(/\u0000+$/g, '')
}

function concatBytes(parts) {
  let length = 0
  for (let i = 0; i < parts.length; i++) length += parts[i].length
  if (length > MAX_BOOK_TEXT_CHARS * 2) throw new Error('UMD 解压正文超过 16 MiB 限制')
  const out = new Uint8Array(length)
  let offset = 0
  for (let i = 0; i < parts.length; i++) { out.set(parts[i], offset); offset += parts[i].length }
  return out
}

function reverseBits(value, count) {
  let result = 0
  for (let i = 0; i < count; i++) { result = (result << 1) | (value & 1); value >>>= 1 }
  return result
}

function huffman(lengths) {
  let max = 0
  const counts = []
  for (let i = 0; i < lengths.length; i++) {
    const n = lengths[i]
    if (n > max) max = n
    if (n) counts[n] = (counts[n] || 0) + 1
  }
  if (!max) throw new Error('DEFLATE Huffman 表为空')
  const next = []
  let code = 0
  for (let bits = 1; bits <= max; bits++) {
    code = (code + (counts[bits - 1] || 0)) << 1
    next[bits] = code
  }
  const tables = []
  for (let sym = 0; sym < lengths.length; sym++) {
    const len = lengths[sym]
    if (!len) continue
    const canonical = next[len]++
    if (!tables[len]) tables[len] = []
    tables[len][canonical] = sym
  }
  return { tables, max }
}

function inflateRaw(input, start, end, expected) {
  let bitPos = start * 8
  const output = new Uint8Array(Math.min(Math.max(expected || 4096, 256), MAX_ENTRY_BYTES))
  let out = output
  let used = 0
  function readBits(count) {
    let value = 0
    for (let i = 0; i < count; i++) {
      const bytePos = bitPos >> 3
      if (bytePos >= end) throw new Error('DEFLATE 数据意外结束')
      value |= ((input[bytePos] >> (bitPos & 7)) & 1) << i
      bitPos++
    }
    return value
  }
  function ensure(extra) {
    if (used + extra <= out.length) return
    let size = out.length
    while (size < used + extra) size = Math.min(MAX_ENTRY_BYTES, size * 2)
    if (size < used + extra) throw new Error('解压内容超过单项大小限制')
    const next = new Uint8Array(size)
    next.set(out.subarray(0, used))
    out = next
  }
  function symbol(tree) {
    let code = 0
    for (let len = 1; len <= tree.max; len++) {
      code = (code << 1) | readBits(1)
      const table = tree.tables[len]
      if (table && table[code] !== undefined) return table[code]
    }
    throw new Error('DEFLATE Huffman 编码无效')
  }
  const lengthBase = [3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258]
  const lengthExtra = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0]
  const distBase = [1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
  const distExtra = [0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]
  let final = 0
  while (!final) {
    final = readBits(1)
    const type = readBits(2)
    if (type === 0) {
      bitPos = (bitPos + 7) & ~7
      const p = bitPos >> 3
      if (p + 4 > end) throw new Error('DEFLATE stored block 不完整')
      const len = input[p] | (input[p + 1] << 8)
      const nlen = input[p + 2] | (input[p + 3] << 8)
      if (((len ^ 0xffff) & 0xffff) !== nlen || p + 4 + len > end) throw new Error('DEFLATE stored block 长度错误')
      ensure(len); out.set(input.subarray(p + 4, p + 4 + len), used); used += len
      bitPos = (p + 4 + len) * 8
      continue
    }
    if (type === 3) throw new Error('DEFLATE block 类型无效')
    let litTree, distTree
    if (type === 1) {
      const lit = [], dist = []
      for (let i = 0; i <= 287; i++) lit[i] = i <= 143 ? 8 : (i <= 255 ? 9 : (i <= 279 ? 7 : 8))
      for (let i = 0; i < 32; i++) dist[i] = 5
      litTree = huffman(lit); distTree = huffman(dist)
    } else {
      const hlit = readBits(5) + 257
      const hdist = readBits(5) + 1
      const hclen = readBits(4) + 4
      const order = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]
      const codeLengths = new Array(19).fill(0)
      for (let i = 0; i < hclen; i++) codeLengths[order[i]] = readBits(3)
      const codeTree = huffman(codeLengths)
      const all = []
      while (all.length < hlit + hdist) {
        const v = symbol(codeTree)
        if (v <= 15) all.push(v)
        else if (v === 16) {
          if (!all.length) throw new Error('DEFLATE repeat 缺少前值')
          const count = readBits(2) + 3, prev = all[all.length - 1]
          for (let j = 0; j < count; j++) all.push(prev)
        } else if (v === 17) {
          const count = readBits(3) + 3
          for (let j = 0; j < count; j++) all.push(0)
        } else if (v === 18) {
          const count = readBits(7) + 11
          for (let j = 0; j < count; j++) all.push(0)
        }
        if (all.length > hlit + hdist) throw new Error('DEFLATE code length 超出范围')
      }
      litTree = huffman(all.slice(0, hlit))
      distTree = huffman(all.slice(hlit))
    }
    while (true) {
      const sym = symbol(litTree)
      if (sym < 256) { ensure(1); out[used++] = sym; continue }
      if (sym === 256) break
      if (sym < 257 || sym > 285) throw new Error('DEFLATE length 符号无效')
      const li = sym - 257
      const length = lengthBase[li] + readBits(lengthExtra[li])
      const ds = symbol(distTree)
      if (ds > 29) throw new Error('DEFLATE distance 符号无效')
      const distance = distBase[ds] + readBits(distExtra[ds])
      if (distance > used) throw new Error('DEFLATE distance 超出输出范围')
      ensure(length)
      for (let j = 0; j < length; j++) { out[used] = out[used - distance]; used++ }
    }
  }
  return out.slice(0, used)
}

function inflateZlib(data) {
  if (data.length < 6) throw new Error('zlib 数据太短')
  const cmf = data[0], flg = data[1]
  if ((cmf & 15) !== 8 || (((cmf << 8) | flg) % 31) !== 0) throw new Error('UMD zlib 头无效')
  if (flg & 32) throw new Error('暂不支持带预设字典的 zlib 数据')
  const start = 2
  return inflateRaw(data, start, data.length - 4, 4096)
}

function zipEntries(bytes) {
  let eocd = -1
  const min = Math.max(0, bytes.length - 65557)
  for (let i = bytes.length - 22; i >= min; i--) {
    if (u32(bytes, i) === 0x06054b50) { eocd = i; break }
  }
  if (eocd < 0) throw new Error('EPUB ZIP 目录不存在')
  const count = u16(bytes, eocd + 10)
  const centralOffset = u32(bytes, eocd + 16)
  const entries = {}
  let p = centralOffset
  for (let i = 0; i < count; i++) {
    if (u32(bytes, p) !== 0x02014b50) throw new Error('EPUB ZIP 目录损坏')
    const flags = u16(bytes, p + 8), method = u16(bytes, p + 10)
    const compressed = u32(bytes, p + 20), size = u32(bytes, p + 24)
    const nameLen = u16(bytes, p + 28), extraLen = u16(bytes, p + 30), commentLen = u16(bytes, p + 32)
    const localOffset = u32(bytes, p + 42)
    const name = decodeUtf8(bytes.subarray(p + 46, p + 46 + nameLen))
    entries[name] = { flags, method, compressed, size, localOffset }
    p += 46 + nameLen + extraLen + commentLen
  }
  return entries
}

function zipRead(bytes, entries, name) {
  const entry = entries[name]
  if (!entry) throw new Error('EPUB 缺少文件：' + name)
  if (entry.flags & 1) throw new Error('暂不支持加密 EPUB')
  if (entry.size > MAX_ENTRY_BYTES) throw new Error('EPUB 单个文件过大')
  const p = entry.localOffset
  if (u32(bytes, p) !== 0x04034b50) throw new Error('EPUB ZIP 本地文件头损坏')
  const start = p + 30 + u16(bytes, p + 26) + u16(bytes, p + 28)
  const end = start + entry.compressed
  if (end > bytes.length) throw new Error('EPUB ZIP 数据越界')
  if (entry.method === 0) {
    if (entry.compressed !== entry.size) throw new Error('EPUB ZIP stored 项长度不一致')
    return bytes.slice(start, end)
  }
  if (entry.method === 8) {
    const data = inflateRaw(bytes, start, end, entry.size)
    if (data.length !== entry.size) throw new Error('EPUB ZIP 解压长度不一致')
    return data
  }
  throw new Error('EPUB 不支持的 ZIP 压缩方式：' + entry.method)
}

function xmlAttr(tag, name) {
  const re = new RegExp("(?:^|\\s)" + name + "\\s*=\\s*([\"'])(.*?)\\1", "i")
  const match = tag.match(re)
  return match ? match[2] : ''
}

function xmlText(value) {
  return String(value || '').replace(/<!\[CDATA\[([\s\S]*?)\]\]>/g, '$1')
    .replace(/&#x([0-9a-f]+);/gi, (_, n) => String.fromCharCode(parseInt(n, 16)))
    .replace(/&#([0-9]+);/g, (_, n) => String.fromCharCode(parseInt(n, 10)))
    .replace(/&nbsp;/gi, ' ').replace(/&amp;/g, '&').replace(/&lt;/g, '<')
    .replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&apos;/g, "'")
}

function cleanXhtml(source) {
  source = source.replace(/<head\b[\s\S]*?<\/head\s*>/gi, '')
  let value = source.replace(/<script\b[\s\S]*?<\/script\s*>/gi, '')
    .replace(/<style\b[\s\S]*?<\/style\s*>/gi, '')
    .replace(/<(br|\/p|\/div|\/h[1-6]|\/li|\/tr|\/section|\/article)\b[^>]*>/gi, '\n')
    .replace(/<[^>]+>/g, '')
  value = xmlText(value).replace(/\r/g, '').replace(/[ \t]+\n/g, '\n')
    .replace(/\n[ \t]+/g, '\n').replace(/\n{3,}/g, '\n\n').trim()
  return value
}

function normalizeZipPath(base, href) {
  const clean = String(href || '').split('#')[0].split('?')[0]
  const joined = (base ? base + '/' : '') + clean
  const parts = []
  joined.split('/').forEach(part => {
    if (!part || part === '.') return
    if (part === '..') parts.pop()
    else parts.push(decodeURIComponent(part))
  })
  return parts.join('/')
}

function parseEpub(bytes) {
  if (bytes.length > MAX_ARCHIVE_BYTES) throw new Error('EPUB 文件超过 64 MB 限制')
  const entries = zipEntries(bytes)
  const container = decodeUtf8(zipRead(bytes, entries, 'META-INF/container.xml'))
  const root = container.match(/<rootfile\b[^>]*>/i)
  if (!root) throw new Error('EPUB container.xml 缺少 rootfile')
  const opfPath = normalizeZipPath('', xmlAttr(root[0], 'full-path'))
  if (!opfPath) throw new Error('EPUB OPF 路径为空')
  const opf = decodeUtf8(zipRead(bytes, entries, opfPath))
  const base = opfPath.slice(0, Math.max(0, opfPath.lastIndexOf('/')))
  const titleMatch = opf.match(/<dc:title\b[^>]*>([\s\S]*?)<\/dc:title>/i)
  const title = titleMatch ? xmlText(titleMatch[1]).trim() : ''
  const manifest = {}
  const itemRe = /<item\b[^>]*>/gi
  let match
  while ((match = itemRe.exec(opf))) {
    const tag = match[0]
    const id = xmlAttr(tag, 'id')
    const href = xmlAttr(tag, 'href')
    if (id && href) manifest[id] = { path: normalizeZipPath(base, href), properties: xmlAttr(tag, 'properties'), mediaType: xmlAttr(tag, 'media-type') }
  }
  const spine = opf.match(/<spine\b[^>]*>([\s\S]*?)<\/spine>/i)
  if (!spine) throw new Error('EPUB OPF 缺少 spine')
  const tocId = xmlAttr(spine[0], 'toc')
  const navItem = Object.keys(manifest).map(id => manifest[id]).find(item => /(^|\s)nav(\s|$)/.test(item.properties))
  const labels = {}
  if (navItem) {
    const nav = decodeUtf8(zipRead(bytes, entries, navItem.path))
    const links = /<a\b[^>]*href\s*=\s*([\"'])(.*?)\1[^>]*>([\s\S]*?)<\/a>/gi
    const navBase = navItem.path.slice(0, Math.max(0, navItem.path.lastIndexOf('/')))
    while ((match = links.exec(nav))) labels[normalizeZipPath(navBase, match[2])] = cleanXhtml(match[3]).replace(/\n/g, ' ').trim()
  } else if (tocId && manifest[tocId]) {
    const ncx = decodeUtf8(zipRead(bytes, entries, manifest[tocId].path))
    const points = /<navPoint\b[\s\S]*?<\/navPoint>/gi
    while ((match = points.exec(ncx))) {
      const src = match[0].match(/<content\b[^>]*src\s*=\s*([\"'])(.*?)\1/i)
      const label = match[0].match(/<text\b[^>]*>([\s\S]*?)<\/text>/i)
      if (src && label) {
        const ncxBase = manifest[tocId].path.slice(0, Math.max(0, manifest[tocId].path.lastIndexOf('/')))
        labels[normalizeZipPath(ncxBase, src[2])] = xmlText(label[2]).trim()
      }
    }
  }
  const refs = /<itemref\b[^>]*>/gi
  const chapters = []
  let text = ''
  let number = 0
  while ((match = refs.exec(spine[1]))) {
    const id = xmlAttr(match[0], 'idref')
    const item = manifest[id]
    if (!item || !/xhtml|html/i.test(item.mediaType)) continue
    const html = decodeUtf8(zipRead(bytes, entries, item.path))
    let chapter = cleanXhtml(html)
    if (!chapter) continue
    const label = labels[item.path] || (html.match(/<title\b[^>]*>([\s\S]*?)<\/title>/i) || [,''])[1]
    const chapterTitle = (xmlText(label).replace(/\s+/g, ' ').trim() || ('第' + (number + 1) + '章')).slice(0, 35)
    number++
    text += (text ? '\n\n' : '') + 'Chapter ' + number + ': ' + chapterTitle + '\n' + chapter
    if (text.length > MAX_BOOK_TEXT_CHARS) throw new Error('EPUB 正文超过 8 MiB 字符限制')
    chapters.push(chapterTitle)
  }
  if (!text) throw new Error('EPUB 没有可读取的正文章节')
  return { text, title, format: 'EPUB', chapters }
}

function parseUmd(bytes) {
  if (bytes.length < 32 || u32(bytes, 0) !== 0xde9a9b89) throw new Error('UMD 文件头无效')
  if (bytes[9] !== 1) throw new Error('暂不支持漫画类 UMD')
  let p = 12
  const metadata = {}
  let chapterOffsets = []
  let chapterTitles = []
  function findMarker(marker, from) {
    for (let i = from; i + 2 < bytes.length; i++) {
      if (bytes[i] === 35 && u16(bytes, i + 1) === marker) return i
    }
    return -1
  }
  for (let guard = 0; guard < 12; guard++) {
    if (p >= bytes.length || bytes[p] !== 35) break
    const type = u16(bytes, p + 1)
    if (type === 0x83 || type === 0x84 || type > 0x0b) break
    const lengthPos = p + 4
    const total = bytes[lengthPos]
    if (!total || total < 5 || lengthPos + total - 1 > bytes.length) break
    const value = bytes.subarray(lengthPos + 1, lengthPos + total - 4)
    metadata[type] = decodeUtf16LE(value)
    p = lengthPos + total
  }
  let offsetMarker = findMarker(0x83, p)
  if (offsetMarker >= 0 && offsetMarker + 18 <= bytes.length) {
    const size = u32(bytes, offsetMarker + 14)
    const count = Math.floor(Math.max(0, size - 9) / 4)
    if (count > 0 && count < 10000 && offsetMarker + 18 + count * 4 <= bytes.length) {
      for (let i = 0; i < count; i++) chapterOffsets.push(u32(bytes, offsetMarker + 18 + i * 4))
    }
    p = offsetMarker + 18 + count * 4
  }
  let titleMarker = findMarker(0x84, p)
  if (titleMarker >= 0) {
    p = titleMarker + 18
    for (let i = 0; i < chapterOffsets.length && p < bytes.length; i++) {
      const len = bytes[p++]
      if (p + len > bytes.length) break
      chapterTitles.push(decodeUtf16LE(bytes.subarray(p, p + len)))
      p += len
    }
  }
  const compressed = []
  let cursor = Math.max(p, titleMarker >= 0 ? p : 12)
  for (let guard = 0; guard < 20000 && cursor + 9 < bytes.length; guard++) {
    if (bytes[cursor] === 0x24) {
      const blockSize = u32(bytes, cursor + 5)
      const dataLength = blockSize - 9
      const start = cursor + 9
      if (blockSize < 9 || dataLength < 6 || start + dataLength > bytes.length) throw new Error('UMD 正文块长度无效')
      compressed.push(inflateZlib(bytes.subarray(start, start + dataLength)))
      cursor = start + dataLength
    } else if (bytes[cursor] === 0x0a) cursor += 6
    else if (bytes[cursor] === 0xf1) cursor += 18
    else break
  }
  if (!compressed.length) throw new Error('UMD 中没有找到文本正文数据块')
  const body = concatBytes(compressed)
  let decoded = decodeUtf16LE(body).replace(/[\u2028\u2029]/g, '\n').replace(/^\uFEFF/, '')
  if (!decoded.trim()) throw new Error('UMD 正文为空')
  const insertions = []
  for (let i = 0; i < chapterOffsets.length && i < chapterTitles.length; i++) {
    const title = chapterTitles[i].replace(/\s+/g, ' ').trim().slice(0, 35)
    if (!title) continue
    const charOffset = Math.max(0, Math.min(decoded.length, Math.floor(chapterOffsets[i] / 2)))
    insertions.push({ offset: charOffset, title, number: i + 1 })
  }
  insertions.sort((a, b) => b.offset - a.offset)
  for (let i = 0; i < insertions.length; i++) {
    const item = insertions[i]
    decoded = decoded.slice(0, item.offset) + '\n\nChapter ' + item.number + ': ' + item.title + '\n' + decoded.slice(item.offset)
  }
  return { text: decoded, title: metadata[2] || '', format: 'UMD', chapters: chapterTitles }
}

export async function parseBookFile(path, options) {
  const ext = String(path || '').split('.').pop().toLowerCase()
  if (ext !== 'epub' && ext !== 'umd') {
    const value = await readBookSource(path)
    const bytes = bytesOf(value)
    const text = await decodePlainText(bytes, value, options && options.encoding)
    return { text, title: '', format: 'TXT', chapters: [] }
  }
  if (ext === 'epub') {
    const module = await import('hyperfile_file_ext_epub').then(m => m.default || m)
    if (!module || typeof module.startEpubParse !== 'function' || typeof module.pollEpubParse !== 'function') {
      throw new Error('当前 HyperFile 原生模块不支持异步 EPUB 解析，请更新应用包')
    }
    const taskId = module.startEpubParse(path)
    let parsed
    while (true) {
      await new Promise(resolve => setTimeout(resolve, 40))
      const status = module.pollEpubParse(taskId)
      if (!status.done) continue
      if (status.error) throw new Error(status.error)
      parsed = status
      break
    }
    return { text: parsed.text || '', title: parsed.title || '', format: 'EPUB', chapters: [] }
  }
  const bytes = bytesOf(await readBinary(path))
  return parseUmd(bytes)
}
