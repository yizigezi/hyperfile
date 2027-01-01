<template>
  <div class="app-page">
    <div class="app-topbar">
      <div class="icon-btn" @click="goBack"><image class="material-icon" src="/assets/icons/arrow_back.png" /></div>
      <text class="app-title">新增书籍</text>
      <div class="top-spacer"></div>
    </div>
    <scroller class="shelf-settings-shelf" :style="{flexDirection: 'row'}" scroll-direction="horizontal" show-scrollbar="false">
      <div class="shelf-setting-card">
        <text class="section-heading">书籍信息</text>
        <text class="reader-setting-label">书名</text>
        <input class="add-book-name-input" :value="bookName" @input="onNameInput" placeholder="输入书名" />
        <text class="reader-setting-label add-book-source">来源：{{ sourceName }}</text>
        <text class="section-heading add-book-heading">阅读排版</text>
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
        <div class="shelf-setting-row" :style="{flexDirection: 'row'}">
          <text class="reader-setting-label">文本编码</text>
          <div class="reader-stepper" :style="{flexDirection: 'row'}">
            <div class="reader-stepper-btn encoding-btn" @click="cycleEncoding"><text class="reader-stepper-value">{{ encodingLabel }}</text></div>
          </div>
        </div>
        <div class="shelf-setting-save add-book-submit" @click="submit" >
          <text class="shelf-setting-save-label">{{ busy ? '正在解析并加入…' : '加入书架' }}</text>
        </div>
      </div>
    </scroller>
    <div class="toast" v-if="toast"><text class="toast-text">{{ toast }}</text></div>
  </div>
</template>
<script>
import { addBook } from '../../utils/Bookshelf.js'
import { getReaderSettings, loadReaderSettings } from '../../utils/ReaderSession.js'
export default {
  name: 'add-book',
  data() {
    return { sourcePath: '', sourceName: '', bookName: '', draft: { fontSize: 17, lineHeight: 1.55, textEncoding: 'auto' }, busy: false, toast: '' }
  },
  computed: {
    encodingLabel() { return this.draft.textEncoding === 'gbk' ? 'GBK' : (this.draft.textEncoding === 'utf8' ? 'UTF-8' : '自动') }
  },
  async created() {
    await loadReaderSettings()
    this.draft = getReaderSettings()
    const options = this.$page && this.$page.options ? this.$page.options : {}
    this.sourcePath = String(options.path || '')
    this.sourceName = String(options.name || this.sourcePath.split('/').pop() || '')
    this.bookName = this.sourceName.replace(/\\.[^.]+$/, '')
    if (!this.sourcePath) this.showToast('未收到书籍文件路径')
  },
  methods: {
    onNameInput(value) { this.bookName = String(value && value.detail ? value.detail.value : value || '') },
    changeFont(delta) { const n = this.draft.fontSize + delta; if (n >= 12 && n <= 32) this.draft.fontSize = n },
    changeLine(delta) { const n = Math.round((this.draft.lineHeight + delta) * 100) / 100; if (n >= 1.2 && n <= 2.2) this.draft.lineHeight = n },
    cycleEncoding() { this.draft.textEncoding = this.draft.textEncoding === 'auto' ? 'utf8' : (this.draft.textEncoding === 'utf8' ? 'gbk' : 'auto') },
    async submit() {
      if (this.busy || !this.sourcePath) return
      if (!String(this.bookName || '').trim()) { this.showToast('书名不能为空'); return }
      this.busy = true
      try {
        const book = await addBook(this.sourcePath, this.bookName.trim(), this.draft, this.sourcePath)
        this.showToast('已加入书架，共 ' + book.pageCount + ' 页')
        this.$page.setTimeout(() => { $falcon.navTo('shelf') }, 700)
      } catch (e) {
        this.showToast('加入书架失败：' + (e && e.message ? e.message : e))
      } finally { this.busy = false }
    },
    showToast(message) { this.toast = message; this.$page.setTimeout(() => { this.toast = '' }, 3000) },
    goBack() { this.$page.finish() }
  }
}
</script>
<style lang="less">
.add-book-name-input { width:100%; height:38px; margin-top:8px; padding:0 10px; color:#e8eaed; background-color:#303134; border-radius:8px; font-size:15px; }
.add-book-source { margin-top:8px; color:#9aa0a6; }
.add-book-heading { margin-top:18px; }
.encoding-btn { width:100px; }
.add-book-submit { margin-top:18px; }
@import '../../styles/material.less';
</style>
