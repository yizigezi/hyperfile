<template>
  <div class="app-page">
    <div class="app-topbar">
      <div class="icon-btn" @click="goBack"><image class="material-icon" src="/assets/icons/arrow_back.png" /></div>
      <text class="app-title">新增书籍</text>
      <div class="top-spacer"></div>
    </div>
    <div class="page-body add-book-page">
      <scroller class="add-book-shelf" :style="{flexDirection: 'row'}" scroll-direction="horizontal" show-scrollbar="false">
        <div class="add-book-feature-card add-book-name-card">
          <text class="section-heading">书籍名称</text>
          <text class="section-subtitle">设置书架中显示的名称</text>
          <div class="add-book-source-panel">
            <text class="add-book-source-label">文件来源</text>
            <text class="add-book-source-name">{{ sourceName }}</text>
          </div>
          <input class="add-book-name-input" :value="bookName" @input="onNameInput" placeholder="输入书名" />
        </div>
        <div class="add-book-feature-card add-book-layout-card">
          <text class="section-heading">阅读排版</text>
          <text class="section-subtitle">调整阅读时的文字显示</text>
          <div class="add-book-setting-block">
            <text class="reader-setting-label">字号</text>
            <div class="reader-stepper add-book-stepper" :style="{flexDirection: 'row'}">
              <div class="reader-stepper-btn shelf-stepper-btn" @click="changeFont(-1)"><image class="material-icon" src="/assets/icons/remove.png" /></div>
              <text class="reader-stepper-value shelf-stepper-value">{{ draft.fontSize }}</text>
              <div class="reader-stepper-btn shelf-stepper-btn" @click="changeFont(1)"><image class="material-icon" src="/assets/icons/add.png" /></div>
            </div>
          </div>
          <div class="add-book-setting-block">
            <text class="reader-setting-label">行距</text>
            <div class="reader-stepper add-book-stepper" :style="{flexDirection: 'row'}">
              <div class="reader-stepper-btn shelf-stepper-btn" @click="changeLine(-0.05)"><image class="material-icon" src="/assets/icons/remove.png" /></div>
              <text class="reader-stepper-value shelf-stepper-value">{{ draft.lineHeight.toFixed(2) }}</text>
              <div class="reader-stepper-btn shelf-stepper-btn" @click="changeLine(0.05)"><image class="material-icon" src="/assets/icons/add.png" /></div>
            </div>
          </div>
        </div>
        <div class="add-book-feature-card add-book-encoding-card">
          <text class="section-heading">编码方式</text>
          <text class="section-subtitle">选择文本文件编码</text>
          <div class="add-book-encoding-value" @click="cycleEncoding">
            <text class="add-book-encoding-label">{{ encodingLabel }}</text>
            <text class="add-book-encoding-hint">点击切换</text>
          </div>
          <text class="add-book-encoding-note">自动 → UTF-8 → GBK</text>
        </div>
      </scroller>
      <div class="add-book-footer">
        <div class="primary-action add-book-submit" @click="submit">
          <text class="primary-action-label">{{ busy ? '正在解析并加入…' : '加入书架' }}</text>
        </div>
      </div>
    </div>
    <div class="toast" v-if="toast"><text class="toast-text">{{ toast }}</text></div>
  </div>
</template><script>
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
@import '../../styles/material.less';
.add-book-page { min-height:0; flex-direction:column; }
.add-book-shelf {
  width:100%;
  flex:1;
  min-height:0;
  margin-top:10px;
  padding:0 16px;
  flex-direction:row;
}
.add-book-card {
  width:322px;
  height:100%;
  min-height:0;
  flex-shrink:0;
  margin-right:12px;
  padding:12px 14px;
  border-radius:24px;
  background-color:@surface-container;
  flex-direction:column;
}
.add-book-source-panel {
  width:100%;
  margin-top:10px;
  padding:9px 12px;
  border-radius:14px;
  background-color:@surface-container-low;
}
.add-book-source-label { color:@on-surface-variant; font-size:12px; }
.add-book-source-name { margin-top:3px; color:@on-surface; font-size:14px; }
.add-book-field-label { margin-top:10px; }
.add-book-name-input {
  width:100%;
  height:42px;
  margin-top:5px;
  padding:0 12px;
  color:@on-surface;
  background-color:@surface-container-high;
  border-radius:12px;
  font-size:15px;
}
.add-book-heading { margin-top:14px; }
.add-book-setting-row { height:42px; min-height:42px; }
.encoding-btn { width:100px; }
.add-book-submit {
  width:100%;
  height:44px;
  min-height:44px;
  margin-top:10px;
  border-radius:22px;
}
<style lang="less">
@import '../../styles/material.less';
.add-book-page {
  min-height:0;
  flex-direction:column;
}
.add-book-shelf {
  width:100%;
  flex:1;
  min-height:0;
  margin-top:10px;
  padding:0 16px;
  flex-direction:row;
}
.add-book-feature-card {
  height:176px;
  flex-shrink:0;
  margin-right:12px;
  padding:12px 14px;
  border-radius:24px;
  background-color:@surface-container;
  flex-direction:column;
}
.add-book-name-card { width:258px; }
.add-book-layout-card { width:258px; }
.add-book-encoding-card { width:196px; }
.add-book-source-panel {
  width:100%;
  margin-top:10px;
  padding:9px 12px;
  border-radius:14px;
  background-color:@surface-container-low;
}
.add-book-source-label { color:@on-surface-variant; font-size:12px; }
.add-book-source-name {
  margin-top:3px;
  color:@on-surface;
  font-size:14px;
  max-width:220px;
  text-overflow:ellipsis;
}
.add-book-name-input {
  width:100%;
  height:42px;
  flex-shrink:0;
  margin-top:10px;
  padding:0 12px;
  color:@on-surface;
  background-color:@surface-container-high;
  border-radius:12px;
  font-size:15px;
}
.add-book-setting-block {
  width:100%;
  flex:1;
  flex-direction:row;
  align-items:center;
  justify-content:space-between;
  border-bottom-width:1px;
  border-bottom-color:@outline-variant;
}
.add-book-stepper { flex-direction:row; align-items:center; }
.add-book-encoding-value {
  width:100%;
  height:68px;
  margin-top:14px;
  border-radius:16px;
  background-color:@primary-container;
  align-items:center;
  justify-content:center;
}
.add-book-encoding-label {
  color:@on-primary-container;
  font-size:20px;
  font-weight:bold;
}
.add-book-encoding-hint {
  margin-top:3px;
  color:@on-primary-container;
  font-size:11px;
}
.add-book-encoding-note {
  margin-top:8px;
  color:@on-surface-variant;
  font-size:11px;
  text-align:center;
}
.add-book-footer {
  width:100%;
  height:56px;
  flex-shrink:0;
  padding:4px 16px 8px;
  align-items:center;
  justify-content:center;
}
.add-book-submit {
  width:100%;
  height:44px;
  min-height:44px;
  margin-top:0;
  border-radius:22px;
}
</style>