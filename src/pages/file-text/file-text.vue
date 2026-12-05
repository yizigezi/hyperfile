<template>
  <div class="reader-page" :style="{flexDirection: 'row'}">
    <div class="left-rail">
      <div class="rail-button back-button" @click="goBack">
        <image class="material-icon" src="/assets/icons/arrow_back.png" />
      </div>
      <text class="rail-progress viewer-file-name">{{ fileName || extension || '文本查看' }}</text>
    </div>

    <div class="center-content">
      <div v-if="loading" class="viewer-message">
        <text>正在读取文件…</text>
      </div>
      <div v-else-if="error" class="viewer-message viewer-error">
        <text class="viewer-message-title">无法查看文件</text>
        <text class="viewer-message-body">{{ error }}</text>
      </div>
      <div v-else class="file-text-content">
        <div v-if="warning" class="preview-warning">
          <text class="preview-warning-text">{{ warning }}</text>
        </div>
        <scroller
          v-if="binary"
          class="reader-scroll-area source-scroll"
          :style="{height: warning ? '194px' : '230px'}"
          scroll-y="true"
          show-scrollbar="false"
        >
          <div class="hex-line" v-for="(line, index) in hexLines" :key="index">
            <text class="hex-line-text">{{ line }}</text>
          </div>
        </scroller>
        <scroller
          v-else-if="mode === 'tree' && structuredTree"
          class="reader-scroll-area tree-scroll"
          :style="{height: warning ? '194px' : '230px'}"
          scroll-y="true"
          show-scrollbar="false"
        >
          <div
            :class="row.hasChildren ? 'toc-row viewer-tree-expandable' : 'toc-row'"
            v-for="row in treeRows"
            :key="row.id"
            :style="{paddingLeft: (12 + row.depth * 18) + 'px'}"
            @click="toggleNode(row.id)"
          >
            <text class="viewer-tree-toggle">{{ row.hasChildren ? (row.expanded ? '−' : '+') : '·' }}</text>
            <text class="toc-label">{{ row.name }}</text>
            <text class="tree-summary">{{ row.summary }}</text>
          </div>
          <text v-if="treeRows.length >= 1000" class="source-limit-note">结构节点较多，仅显示前 1000 项</text>
        </scroller>
        <scroller
          v-else
          class="reader-scroll-area source-scroll"
          :style="{height: warning ? '194px' : '230px'}"
          scroll-y="true"
          show-scrollbar="false"
        >
          <div class="source-line" v-for="(line, index) in sourceRows" :key="index">
            <text class="source-line-number">{{ line.number }}</text>
            <text
              v-for="(token, tokenIndex) in line.tokens"
              :key="tokenIndex"
              :class="'source-token source-token-' + token.kind"
            >{{ token.displayText }}</text>
          </div>
          <text v-if="sourceRowsTruncated" class="source-limit-note">内容较长，后续行未显示；请使用其他工具查看完整文件。</text>
        </scroller>
      </div>
    </div>

    <div class="right-rail">
      <div
        v-if="!binary"
        :class="mode === 'source' ? 'rail-button rail-button-accent' : 'rail-button'"
        @click="mode = 'source'"
      >
        <text class="viewer-mode-label">原文</text>
      </div>
      <div
        v-if="structuredTree && !binary"
        :class="mode === 'tree' ? 'rail-button rail-button-accent' : 'rail-button'"
        @click="mode = 'tree'"
      >
        <text class="viewer-mode-label">结构</text>
      </div>
    </div>
  </div>
</template>

<script>
import { fs } from '../../utils/FileSystem/FileSystem.js'
import {
  MAX_PREVIEW_BYTES,
  decodeUtf8,
  flattenTree,
  isLikelyBinary,
  languageForExtension,
  limitPreviewBytes,
  makeHexPreview,
  makeSourceRows,
  normalizeFileBytes,
  parseJsonTree,
  parseXmlTree
} from '../../utils/FileViewer.js'

export default {
  name: 'file-text',
  data() {
    return {
      filePath: '',
      fileName: '',
      extension: '',
      fileSize: 0,
      loading: false,
      error: '',
      warning: '',
      mode: 'source',
      content: '',
      binary: false,
      hexLines: [],
      structuredTree: null,
      treeError: '',
      expandedIds: [],
      sourceRows: [],
      sourceRowsTruncated: false,
      loadGeneration: 0
    }
  },
  computed: {
    language() {
      return languageForExtension(this.extension)
    },
    treeRows() {
      return flattenTree(this.structuredTree, this.expandedIds)
    }
  },
  methods: {
    onLoad(options) {
      this.loadTarget(options)
    },
    onShow() {
      if (!this.filePath) this.loadTarget()
    },
    onNewOptions(options) {
      this.loadTarget(options)
    },
    onUnload() {
      this.loadGeneration++
    },
    async loadTarget(options) {
      const target = options || (this.$page && this.$page.options) || {}
      if (!target.path) {
        this.error = '文件路径无效'
        return
      }
      if (this.filePath === target.path && (this.loading || this.content || this.binary)) return
      const generation = ++this.loadGeneration
      this.filePath = String(target.path)
      this.fileName = String(target.name || target.path)
      this.extension = String(target.extension || '').toUpperCase()
      this.fileSize = Number(target.size) || 0
      this.loading = true
      this.error = ''
      this.warning = ''
      this.content = ''
      this.binary = false
      this.hexLines = []
      this.sourceRows = []
      this.sourceRowsTruncated = false
      this.structuredTree = null
      this.treeError = ''
      this.expandedIds = []
      this.mode = 'source'
      try {
        const content = await fs.readFile(this.filePath)
        const bytes = normalizeFileBytes(content)
        if (generation !== this.loadGeneration) return
        const bounded = limitPreviewBytes(bytes)
        this.fileSize = bytes.length
        const wasTruncated = bounded.truncated
        const previewBytes = bounded.bytes
        this.binary = isLikelyBinary(previewBytes)
        if (this.binary) {
          this.hexLines = makeHexPreview(previewBytes)
          this.warning = '检测到疑似二进制内容，以下为文件开头的十六进制预览。'
          if (wasTruncated) this.warning += ' 文件超过 128 KB，仅读取开头部分。'
        } else {
          this.content = decodeUtf8(previewBytes).replace(/^\uFEFF/, '')
          const lines = makeSourceRows(this.content, this.language)
          this.sourceRows = lines.rows
          this.sourceRowsTruncated = lines.truncated
          if (this.sourceRowsTruncated) this.warning = '文本行数较多，已限制屏幕渲染数量。'
          if (this.language === 'json' || this.extension === 'JSONC') {
            try {
              this.structuredTree = parseJsonTree(this.content)
            } catch (e) {
              this.treeError = 'JSON 解析失败，已保留原文查看。'
            }
          } else if (this.language === 'xml') {
            try {
              this.structuredTree = parseXmlTree(this.content)
            } catch (e) {
              this.treeError = 'XML 解析失败，已保留原文查看。'
            }
          }
          if (this.structuredTree) {
            this.mode = 'tree'
            this.expandedIds = [this.structuredTree[0].id]
          } else if (this.treeError) {
            this.warning = this.treeError
          }
          if (wasTruncated) {
            this.warning = (this.warning ? this.warning + ' ' : '')
              + '文件超过 128 KB，仅显示前 128 KB，避免一次加载过大内容。'
          }
        }
      } catch (e) {
        if (generation === this.loadGeneration) {
          this.error = e && e.message ? e.message : String(e)
        }
      } finally {
        if (generation === this.loadGeneration) this.loading = false
      }
    },
    toggleNode(id) {
      const index = this.expandedIds.indexOf(id)
      const next = this.expandedIds.slice()
      if (index >= 0) next.splice(index, 1)
      else next.push(id)
      this.expandedIds = next
    },
    goBack() {
      this.$page.finish()
    }
  }
}
</script>

<style lang="less">
@import '../../styles/material.less';

.file-text-content { flex: 1; min-height: 0; flex-direction: column; }
.preview-warning { height: 30px; min-height: 30px; align-items: center; justify-content: center; margin-bottom: 6px; padding: 0 8px; border-radius: 12px; background-color: @secondary-container; }
.preview-warning-text { color: @on-secondary-container; font-size: 12px; text-align: center; }
.source-scroll { padding: 4px; background-color: @surface-container; }
.source-line { width: 100%; min-height: 22px; flex-direction: row; align-items: flex-start; }
.source-line-number { width: 38px; min-width: 38px; color: @on-surface-variant; font-size: 12px; line-height: 20px; text-align: right; padding-right: 8px; }
.source-token { color: @on-surface; font-size: 14px; line-height: 20px; font-family: monospace; }
.source-token-keyword { color: @primary; }
.source-token-string { color: @secondary; }
.source-token-comment { color: @on-surface-variant; }
.source-token-number { color: @tertiary; }
.source-token-tag { color: @primary; }
.source-token-attribute { color: @secondary; }
.source-token-punctuation { color: @tertiary; }
.hex-line { min-height: 24px; flex-direction: row; padding: 0 8px; }
.hex-line-text { color: @error; font-size: 14px; line-height: 22px; font-family: monospace; }
.tree-scroll { padding: 4px; }
.viewer-tree-expandable { background-color: @surface-container-high; }
.viewer-tree-toggle { width: 24px; min-width: 24px; color: @primary; font-size: 17px; text-align: center; }
.tree-summary { flex: 1; color: @on-surface-variant; font-size: 13px; margin-left: 8px; }
.source-limit-note { min-height: 30px; color: @on-surface-variant; font-size: 12px; }
.viewer-mode-label { color: @on-surface; font-size: 13px; font-weight: bold; }
.viewer-file-name { width: 60px; max-height: 72px; overflow: hidden; text-overflow: ellipsis; }
.viewer-message { flex: 1; flex-direction: column; align-items: center; justify-content: center; color: @on-surface-variant; font-size: 17px; text-align: center; }
.viewer-error { color: @error; }
.viewer-message-title { margin-bottom: 8px; color: @error; font-size: 18px; font-weight: bold; }
.viewer-message-body { color: @on-surface-variant; font-size: 14px; }
</style>
