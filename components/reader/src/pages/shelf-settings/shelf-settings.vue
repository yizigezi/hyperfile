<template>
  <div class="app-page">
    <div class="app-topbar">
      <div class="icon-btn" @click="goBack"><image class="material-icon" src="/assets/icons/arrow_back.png" /></div>
      <text class="app-title">{{ book ? book.name : '默认阅读设置' }}</text>
      <div class="top-spacer"></div>
    </div>
    <div class="local-status" v-if="loading"><text class="empty-text">正在读取设置…</text></div>
    <scroller v-else class="shelf-settings-shelf" :style="{flexDirection: 'row'}" scroll-direction="horizontal" show-scrollbar="false">
      <div class="shelf-setting-card">
        <text class="section-heading">阅读排版</text>
        <div class="shelf-setting-row" :style="{flexDirection: 'row'}">
          <text class="reader-setting-label">字号</text>
          <div class="reader-stepper" :style="{flexDirection: 'row'}">
            <div class="reader-stepper-btn shelf-stepper-btn" @click="changeFont(-1)"><image class="material-icon" src="/assets/icons/remove.png" /></div>
            <text class="reader-stepper-value shelf-stepper-value">{{ draft.fontSize }}</text>
            <div class="reader-stepper-btn shelf-stepper-btn" @click="changeFont(1)"><image class="material-icon" src="/assets/icons/add.png" /></div>
          </div>
        </div>
        <div class="shelf-setting-row" :style="{flexDirection: 'row'}">
          <text class="reader-setting-label">行距</text>
          <div class="reader-stepper" :style="{flexDirection: 'row'}">
            <div class="reader-stepper-btn shelf-stepper-btn" @click="changeLine(-0.05)"><image class="material-icon" src="/assets/icons/remove.png" /></div>
            <text class="reader-stepper-value shelf-stepper-value">{{ draft.lineHeight.toFixed(2) }}</text>
            <div class="reader-stepper-btn shelf-stepper-btn" @click="changeLine(0.05)"><image class="material-icon" src="/assets/icons/add.png" /></div>
          </div>
        </div>
        <div class="shelf-setting-save" @click="save">
          <text class="shelf-setting-save-label">{{ book ? '应用并重新分页' : '保存默认设置' }}</text>
        </div>
      </div>
    </scroller>
    <div class="toast" v-if="toast"><text class="toast-text">{{ toast }}</text></div>
    <div class="dialog-mask" v-if="confirmVisible">
      <div class="dialog-card">
        <text class="dialog-title">重新分页</text>
        <text class="dialog-description">将根据书架保存的原件重新生成分页缓存，继续吗？</text>
        <div class="dialog-actions">
          <div class="dialog-button" @click="confirmVisible = false"><text class="dialog-button-label">取消</text></div>
          <div class="dialog-button dialog-button-primary" @click="apply"><text class="dialog-button-primary-label">继续</text></div>
        </div>
      </div>
    </div>
  </div>
</template>
<script>
import { updateBookSettings } from '../../utils/Bookshelf.js'
import { getReaderSettings, setReaderSettings, loadReaderSettings } from '../../utils/ReaderSession.js'
export default {
  name: 'shelf-settings',
  data() {
    return { book: null, draft: { fontSize: 17, lineHeight: 1.55 }, loading: true, confirmVisible: false, toast: '' }
  },
  async created() {
    await loadReaderSettings()
    this.draft = getReaderSettings()
    const options = this.$page && this.$page.options ? this.$page.options : {}
    if (options.bookId) {
      const { listBooks } = await import('../../utils/Bookshelf.js')
      const books = await listBooks()
      this.book = books.find(item => item.id === options.bookId) || null
      if (this.book) this.draft = { fontSize: this.book.fontSize, lineHeight: this.book.lineHeight }
    }
    this.loading = false
  },
  methods: {
    changeFont(delta) { const n = this.draft.fontSize + delta; if (n >= 12 && n <= 32) this.draft.fontSize = n },
    changeLine(delta) { const n = Math.round((this.draft.lineHeight + delta) * 100) / 100; if (n >= 1.2 && n <= 2.2) this.draft.lineHeight = n },
    save() {
      if (!this.book) { setReaderSettings(this.draft); this.showToast('默认阅读设置已保存'); return }
      if (this.book.fontSize === this.draft.fontSize && this.book.lineHeight === this.draft.lineHeight) { this.showToast('设置未变化'); return }
      this.confirmVisible = true
    },
    async apply() {
      this.confirmVisible = false
      try {
        this.book = await updateBookSettings(this.book.id, this.draft)
        this.showToast('分页已更新')
      } catch (e) { this.showToast('重新分页失败：' + (e && e.message ? e.message : e)) }
    },
    showToast(message) { this.toast = message; this.$page.setTimeout(() => { this.toast = '' }, 2500) },
    goBack() { this.$page.finish() }
  }
}
</script>
<style lang="less">
@import '../../styles/material.less';
</style>
