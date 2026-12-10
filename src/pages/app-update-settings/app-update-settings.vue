<template>
  <div class="app-page">
    <div class="app-topbar">
      <div class="icon-btn" @click="goBack"><image class="material-icon" src="/assets/icons/arrow_back.png" /></div>
      <text class="app-title">更新设置</text>
      <div class="top-spacer"></div>
      <div class="icon-btn" @click="openNotifications"><image class="material-icon" src="/assets/icons/history.png" /></div>
    </div>
    <div class="component-settings-card">
      <text class="section-heading">更新频道</text>
      <text class="setting-description">稳定版跟随 master，开发版跟随 feature/component-ecosystem。</text>
      <text class="about-channel-label">当前频道：{{ channel === 'dev' ? '开发版' : '稳定版' }}</text>
      <div class="about-channel-switch">
        <div :class="channel === 'stable' ? 'about-channel-option about-channel-option-active' : 'about-channel-option'" @click="setChannel('stable')"><text>稳定版</text></div>
        <div :class="channel === 'dev' ? 'about-channel-option about-channel-option-active' : 'about-channel-option'" @click="setChannel('dev')"><text>开发版</text></div>
      </div>
      <text v-if="status" class="setting-description">{{ status }}</text>
    </div>
  </div>
</template>
<script>
import { fs } from '../../utils/FileSystem/FileSystem.js'
const DIR = '/userdisk/HyperFile_Data'
const FILE = DIR + '/update-settings.json'
export default {
  name: 'app-update-settings',
  data() { return { channel: 'stable', status: '' } },
  created() { this.load() },
  methods: {
    async load() {
      try {
        const value = JSON.parse(String(await fs.readFile(FILE) || '{}'))
        this.channel = value.channel === 'dev' ? 'dev' : 'stable'
      } catch (e) { this.channel = 'stable' }
    },
    async setChannel(value) {
      this.channel = value === 'dev' ? 'dev' : 'stable'
      try {
        await fs.mkdir(DIR)
        await fs.writeFile(FILE, JSON.stringify({ channel: this.channel }))
        this.status = '更新频道已保存，返回更新页后可重新检查'
      } catch (e) { this.status = '保存失败：' + (e && e.message ? e.message : e) }
    },
    openNotifications() { $falcon.navTo('notifications') },
    goBack() { this.$page.finish() }
  }
}
</script>
<style lang="less">
@import '../../styles/material.less';
.component-settings-card { margin:18px; padding:18px; border-radius:14px; background-color:@surface-container; }
.about-channel-label { margin-top:12px; color:@on-surface-variant; font-size:11px; }
.about-channel-switch { margin-top:6px; flex-direction:row; }
.about-channel-option { min-width:62px; height:30px; margin-right:6px; padding:0 10px; align-items:center; justify-content:center; border-radius:15px; background-color:@surface-container; }
.about-channel-option text { color:@on-surface-variant; font-size:11px; }
.about-channel-option-active { background-color:@primary-container; }
.about-channel-option-active text { color:@on-primary-container; font-weight:bold; }
</style>
