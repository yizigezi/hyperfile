<template>
  <div class="reader-page" :style="{flexDirection: 'row'}">
    <div class="left-rail">
      <div class="rail-button back-button" @click="goBack">
        <image class="material-icon" src="/assets/icons/arrow_back.png" />
      </div>
      <text class="rail-progress image-name">{{ fileName || '图片查看' }}</text>
      <text class="rail-progress image-zoom-label">{{ Math.round(zoom * 100) }}%</text>
    </div>

    <div class="center-content">
      <div v-if="loading" class="viewer-message">
        <text>正在读取图片…</text>
      </div>
      <div v-else-if="error" class="viewer-message image-error">
        <text class="image-error-title">无法打开图片</text>
        <text class="image-error-message">{{ error }}</text>
      </div>
      <scroller v-else class="reader-scroll-area image-scroll-area" scroll-x="true" scroll-y="true" show-scrollbar="false">
        <div class="image-canvas" :style="{width: scalePercent, height: scalePercent}">
          <image
            class="image-content"
            :src="imageSource"
            width="100%"
            height="100%"
            mode="aspectFit"
          />
        </div>
      </scroller>
    </div>

    <div class="right-rail">
      <div class="rail-button" @click="changeZoom(-0.25)">
        <image class="material-icon" src="/assets/icons/remove.png" />
      </div>
      <div class="rail-button rail-button-accent" @click="resetZoom">
        <text class="image-reset-label">适配</text>
      </div>
      <div class="rail-button" @click="changeZoom(0.25)">
        <image class="material-icon" src="/assets/icons/add.png" />
      </div>
    </div>
  </div>
</template>

<script>
import { fs } from '../../utils/FileSystem/FileSystem.js'
import { encodeBase64, normalizeFileBytes, scaleImagePercent } from '../../utils/FileViewer.js'

const IMAGE_MIME_TYPES = {
  JPG: 'image/jpeg',
  JPEG: 'image/jpeg',
  PNG: 'image/png',
  GIF: 'image/gif',
  WEBP: 'image/webp',
  BMP: 'image/bmp'
}

function isDirectory(stat) {
  if (!stat) return false
  if (typeof stat.isDirectory === 'function') return stat.isDirectory()
  return stat.isDirectory === true
}

function imageBytes(content) {
  if (typeof ArrayBuffer !== 'undefined' && content instanceof ArrayBuffer) {
    return new Uint8Array(content)
  }
  if (typeof ArrayBuffer !== 'undefined' && ArrayBuffer.isView
    && ArrayBuffer.isView(content)) {
    return new Uint8Array(content.buffer, content.byteOffset, content.byteLength)
  }
  return normalizeFileBytes(content)
}

export default {
  name: 'image-viewer',
  data() {
    return {
      filePath: '',
      fileName: '',
      imageSource: '',
      zoom: 1,
      error: '',
      loading: false,
      loadGeneration: 0
    }
  },
  computed: {
    scalePercent() {
      return scaleImagePercent(this.zoom)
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
      const generation = ++this.loadGeneration
      const path = String(target.path)
      const extension = path.split('.').pop().toUpperCase()
      this.filePath = path
      this.fileName = String(target.name || target.path)
      this.imageSource = ''
      this.error = ''
      this.zoom = 1
      this.loading = true
      try {
        const stat = await fs.stat(path)
        if (generation !== this.loadGeneration) return
        if (isDirectory(stat)) throw new Error('目标路径是文件夹')
        const content = await fs.readFile(path)
        if (generation !== this.loadGeneration) return
        if (typeof content === 'string') {
          if (!content.length) throw new Error('图片文件为空')
          this.imageSource = path
        } else {
          const bytes = imageBytes(content)
          if (!bytes.length) throw new Error('图片文件为空')
          const mime = IMAGE_MIME_TYPES[extension] || 'application/octet-stream'
          this.imageSource = 'data:' + mime + ';base64,' + encodeBase64(bytes)
        }
      } catch (e) {
        if (generation === this.loadGeneration) {
          this.error = e && e.message ? e.message : String(e)
        }
      } finally {
        if (generation === this.loadGeneration) this.loading = false
      }
    },
    changeZoom(delta) {
      const next = Math.max(0.5, Math.min(3, this.zoom + delta))
      this.zoom = Math.round(next * 100) / 100
    },
    resetZoom() {
      this.zoom = 1
    },
    goBack() {
      this.$page.finish()
    }
  }
}
</script>

<style lang="less">
@import '../../styles/material.less';

.image-name { width: 60px; max-height: 72px; overflow: hidden; text-overflow: ellipsis; }
.image-zoom-label { color: @primary; font-weight: bold; }
.image-canvas { width: 624px; height: 230px; min-width: 624px; min-height: 230px; align-items: center; justify-content: center; }
.image-content { width: 100%; height: 100%; object-fit: contain; }
.image-error { align-items: center; justify-content: center; }
.image-error-title { color: @error; font-size: 18px; font-weight: bold; }
.image-error-message { color: @on-surface-variant; font-size: 14px; margin-top: 8px; text-align: center; }
.image-reset-label { color: @on-primary-container; font-size: 13px; font-weight: bold; }
</style>
