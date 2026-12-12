<template>
  <div class="component-manager-page">
    <div class="component-manager-header">
      <div class="component-back" @click="goBack"><image class="component-settings-icon" src="/assets/icons/arrow_back.png" /></div>
      <text class="component-title">组件管理</text>
      <div class="component-refresh" @click="refresh"><text>刷新</text></div>
      <div class="component-notification" @click="openSettings"><image class="component-settings-icon" src="/assets/icons/settings.png" /></div>
      <div class="component-notification" @click="openNotifications"><image class="component-settings-icon" src="/assets/icons/history.png" /></div>
    </div>

    <scroller class="component-list" scroll-y="true" show-scrollbar="false">
      <text v-if="loading" class="component-empty">正在获取组件 Release…</text>
      <text v-else-if="error" class="component-error">{{ error }}</text>
      <text v-else-if="releases.length === 0" class="component-empty">当前通道暂无可用组件</text>

      <div class="component-card" v-for="release in releases" :key="release.id">
        <div class="component-card-main">
          <div class="component-card-copy">
            <text class="component-name">Video Player</text>
            <text class="component-version">{{ release.tag_name }}</text>
            <text class="component-date">{{ release.updateState === 'available' ? '发现新提交，可更新' : (release.updateState === 'current' ? '当前提交已是最新' : (release.updateState === 'unknown' && installed ? '当前安装版本缺少提交记录' : '')) }}</text>
            <text class="component-description">{{ release.name || 'X5 ARMv7HF 独立视频播放器' }}</text>
            <text class="component-date">{{ formatDate(release.published_at) }}</text>
          </div>
          <div class="component-actions">
            <text v-if="installed" class="component-installed">已安装</text>
            <div v-if="installed" class="component-uninstall" @click="uninstallInstalled">
              <text class="component-uninstall-label">卸载</text>
            </div>
            <div class="component-install" :class="installingId === release.id ? 'component-install-disabled' : ''" @click="installRelease(release)">
              <text class="component-install-label">{{ installingId === release.id ? '处理中…' : (installed ? '更新组件' : '下载并安装') }}</text>
            </div>
          </div>
        </div>
      </div>

      <div class="component-status" v-if="status">
        <text class="component-status-text">{{ status }}</text>
      </div>
      <div class="component-footer">
        <text class="component-footer-text">安装前会校验组件 ID、设备架构及 SHA256。下载失败时可配置 GitHub Release 代理前缀。</text>
      </div>
    </scroller>
  </div>
</template>

<script>
import { fs } from '../../utils/FileSystem/FileSystem.js'
import { beginTextEdit } from '../../utils/FalconTextInput.js'
import { addNotification, updateNotification, completeNotification } from '../../utils/Notifications.js'

const APP_ID = '8026111800000010'
const COMPONENT_NAME = '视频播放器'
const COMPONENT_ID = 'hyperfile.video-player'
const DATA_DIR = '/userdisk/HyperFile_Data/components'
const SETTINGS_FILE = DATA_DIR + '/settings.json'
const REGISTRY_FILE = DATA_DIR + '/registry.json'
const TASK_SCRIPT = DATA_DIR + '/component-manager-task.sh'

export default {
  name: 'component-manager',
  data() {
    return {
      releases: [],
      installed: false,
      loading: false,
      error: '',
      status: '',
      proxyPrefix: '',
      installingId: null,
      settingsOpen: false,
      updateChannel: 'stable'
    }
  },
  methods: {
    onShow() { if (!this.loading) this.loadSettings().then(() => this.refresh()) },
    async onLoad() {
      await this.loadSettings()
      await this.refresh()
    },
    async getNative() {
      const module = await import('hyperfile_local_ops')
      return module.default || module
    },
    async loadSettings() {
      try {
        const raw = await fs.readFile(SETTINGS_FILE)
        const settings = JSON.parse(String(raw || '{}'))
        this.proxyPrefix = String(settings.proxyPrefix || '')
      } catch (e) {
        this.proxyPrefix = ''
      }
      try {
        const raw = await fs.readFile('/userdisk/HyperFile_Data/update-settings.json')
        const settings = JSON.parse(String(raw || '{}'))
        this.updateChannel = settings.channel === 'dev' ? 'dev' : 'stable'
      } catch (e) { this.updateChannel = 'stable' }
    },
    async setUpdateChannel(channel) {
      this.updateChannel = channel === 'dev' ? 'dev' : 'stable'
      try {
        await fs.mkdir('/userdisk/HyperFile_Data')
        await fs.writeFile('/userdisk/HyperFile_Data/update-settings.json', JSON.stringify({ channel: this.updateChannel }))
        await this.refresh()
        this.showStatus('已切换到' + (this.updateChannel === 'dev' ? '开发版' : '稳定版') + '通道')
      } catch (e) { this.error = '保存更新通道失败：' + (e && e.message ? e.message : e) }
    },
    async editProxy() {
      try {
        await beginTextEdit({ text: this.proxyPrefix, placeholder: 'https://ghproxy.net/', maxlength: 256, autofocus: true, multiLinesEditVisible: false, enterButtonText: '完成' }, (value, error) => {
          if (error) this.error = '输入代理地址失败：' + error.message
          else if (typeof value === 'string') {
            this.proxyPrefix = value.trim()
            /* 输入法完成后立即持久化，避免只更新页面状态、离开页面后丢失。 */
            this.saveProxy()
          }
        })
      } catch (e) {
        this.error = '无法打开输入法：' + (e && e.message ? e.message : e)
      }
    },
    async saveProxy() {
      try {
        await fs.mkdir(DATA_DIR)
        await fs.writeFile(SETTINGS_FILE, JSON.stringify({ proxyPrefix: this.proxyPrefix.trim() }))
        this.showStatus('下载源设置已保存')
      } catch (e) {
        this.error = '保存下载源失败：' + (e && e.message ? e.message : e)
      }
    },
    shellQuote(value) {
      return "'" + String(value).replace(/'/g, "'\\''") + "'"
    },
    async runScript(script, timeoutMs) {
      await fs.mkdir(DATA_DIR)
      await fs.writeFile(TASK_SCRIPT, script)
      const native = await this.getNative()
      const task = await native.runScript(TASK_SCRIPT)
      const deadline = Date.now() + (timeoutMs || 180000)
      while (Date.now() < deadline) {
        const result = await native.taskStatus(task.taskId)
        if (!result.running) {
          if (Number(result.exitCode) !== 0) {
            throw new Error(String(result.output || '任务执行失败'))
          }
          return result.output || ''
        }
        await new Promise(resolve => setTimeout(resolve, 500))
      }
      throw new Error('任务超时')
    },
    async getCurlCaOption() {
      const native = await this.getNative()
      const caPath = await native.ensureCaBundle()
      return '--cacert ' + this.shellQuote(caPath)
    },
    async fetchFile(url, outputPath) {
      const proxied = this.assetUrl(url)
      const caOption = await this.getCurlCaOption()
      const command = 'curl ' + caOption + ' --fail --location --silent --show-error --retry 2 --connect-timeout 15 --max-time 90 --proto "=https" --tlsv1.2 --output ' + this.shellQuote(outputPath) + ' '
      let script = '#!/bin/sh\nset -eu\n'
      if (proxied !== url) {
        script += 'if ! ' + command + this.shellQuote(proxied) + '; then\n  ' + command + this.shellQuote(url) + '\nfi\n'
      } else {
        script += command + this.shellQuote(url) + '\n'
      }
      await this.runScript(script, 120000)
    },
    async refresh() {
      this.loading = true
      this.error = ''
      try {
        const registryUrl = 'https://raw.githubusercontent.com/yizigezi/hyperfile/' + (this.updateChannel === 'dev' ? 'feature/component-ecosystem' : 'master') + '/components/registry.json'
        await this.fetchFile(registryUrl, REGISTRY_FILE)
        const raw = await fs.readFile(REGISTRY_FILE)
        const registry = JSON.parse(String(raw || '{}'))
        const component = Array.isArray(registry.components)
          ? registry.components.find(item => item.id === COMPONENT_ID)
          : null
        const latestCommit = component && String(this.updateChannel === 'dev' ? component.latestDevCommit || '' : component.latestStableCommit || '').toLowerCase()
        let installedRecord = {}
        try { installedRecord = JSON.parse(String(await fs.readFile(DATA_DIR + '/installed.json') || '{}')) || {} } catch (e) { installedRecord = {} }
        const tag = component && (this.updateChannel === 'dev' ? component.latestDevTag : component.latestStableTag)
        this.releases = tag ? [{
          id: tag,
          tag_name: tag,
          commit: latestCommit,
          updateState: !installed ? 'not-installed' : (!installedRecord.commit || !latestCommit ? 'unknown' : (String(installedRecord.commit).toLowerCase() === latestCommit ? 'current' : 'available')),
          name: (this.updateChannel === 'dev' ? '开发版 · ' : '稳定版 · ') + tag,
          prerelease: this.updateChannel === 'dev',
          published_at: component.updatedAt || '',
          assets: ['HyperVideoPlayer.amr', 'release-manifest.json', 'SHA256SUMS'].map(name => ({
            name,
            browser_download_url: 'https://github.com/yizigezi/hyperfile/releases/download/' + encodeURIComponent(tag) + '/' + name
          }))
        }] : []
        const native = await this.getNative()
        const apps = await native.listApps()
        this.installed = Array.isArray(apps) && apps.some(app => String(app.appid || app.appId || '') === APP_ID)
        if (this.releases.length) this.releases[0].updateState = !this.installed ? 'not-installed' : (!installedRecord.commit || !latestCommit ? 'unknown' : (String(installedRecord.commit).toLowerCase() === latestCommit ? 'current' : 'available'))
        if (!this.releases.length) this.status = '当前通道没有可用的' + COMPONENT_NAME + '组件'
      } catch (e) {
        this.error = '读取组件列表失败：' + (e && e.message ? e.message : e)
      } finally {
        this.loading = false
      }
    },
    assetUrl(url) {
      const prefix = String(this.proxyPrefix || '').trim()
      if (!prefix) return url
      return prefix.replace(/\/+$/, '') + '/' + String(url)
    },
    async uninstallInstalled() {
      if (!this.installed || this.installingId) return
      this.installingId = 'uninstall'
      try {
        const native = await this.getNative()
        const task = await native.uninstallApp(APP_ID)
        await this.waitTask(native, task.taskId, 180000)
        this.installed = false
        try {
          await fs.rm(DATA_DIR + '/installed.json')
        } catch (e) {}
        this.showStatus(COMPONENT_NAME + '已卸载')
        await this.refresh()
      } catch (e) {
        this.error = '卸载失败：' + (e && e.message ? e.message : e)
      } finally {
        this.installingId = null
      }
    },
    async installRelease(release) {
      let noticeId = null
      if (!release || this.installingId) return
      const assets = release.assets || []
      const findAsset = name => assets.find(asset => asset.name === name)
      const amr = findAsset('HyperVideoPlayer.amr')
      const manifestAsset = findAsset('release-manifest.json')
      const sums = findAsset('SHA256SUMS')
      if (!amr || !manifestAsset || !sums) {
        this.error = 'Release 缺少安装包或校验文件'
        return
      }
      this.installingId = release.id
      this.error = ''
      this.status = '正在下载组件及校验文件…'
      try {
        noticeId = await addNotification({ title: '安装' + COMPONENT_NAME + '组件', message: '正在准备下载…', progress: 5 })
        const amrPath = DATA_DIR + '/HyperVideoPlayer.amr'
        const manifestPath = DATA_DIR + '/release-manifest.json'
        const sumsPath = DATA_DIR + '/SHA256SUMS'
        const urls = [manifestAsset.browser_download_url, amr.browser_download_url, sums.browser_download_url]
        const outputs = [manifestPath, amrPath, sumsPath]
        const caOption = await this.getCurlCaOption()
        for (let i = 0; i < urls.length; i++) {
          await updateNotification(noticeId, { message: '正在下载 ' + ['release-manifest.json', 'HyperVideoPlayer.amr', 'SHA256SUMS'][i] + '（' + (i + 1) + '/3）', progress: 8 + i * 22 })
          const primary = this.assetUrl(urls[i])
          const command = 'curl ' + caOption + ' --fail --location --silent --show-error --retry 2 --connect-timeout 15 --max-time 180 --proto "=https" --tlsv1.2 --output ' + this.shellQuote(outputs[i]) + ' '
          let script = '#!/bin/sh\nset -eu\n'
          if (primary !== urls[i]) script += 'if ! ' + command + this.shellQuote(primary) + '; then\n  ' + command + this.shellQuote(urls[i]) + '\nfi\n'
          else script += command + this.shellQuote(urls[i]) + '\n'
          await this.runScript(script, 210000)
          await updateNotification(noticeId, { progress: 12 + (i + 1) * 22 })
        }
        await updateNotification(noticeId, { message: '下载完成，正在校验 SHA256…', progress: 82 })
        await this.runScript('#!/bin/sh\nset -eu\ncd ' + this.shellQuote(DATA_DIR) + '\nsha256sum -c SHA256SUMS\n', 90000)

        const manifestRaw = await fs.readFile(manifestPath)
        const manifest = JSON.parse(String(manifestRaw || '{}'))
        if (manifest.id !== COMPONENT_ID || String(manifest.appId) !== APP_ID || manifest.channel !== this.updateChannel || (release.commit && String(manifest.build && manifest.build.commit || '').toLowerCase() !== String(release.commit).toLowerCase())) {
          throw new Error('组件身份不匹配，已拒绝安装')
        }
        if (!Array.isArray(manifest.platform) || manifest.platform.indexOf('youdao-x5') < 0 ||
            !Array.isArray(manifest.architecture) || manifest.architecture.indexOf('armv7hf') < 0) {
          throw new Error('组件不适用于当前设备')
        }
        await updateNotification(noticeId, { message: '校验通过，正在调用系统安装器…', progress: 92 })
        this.status = '校验通过，正在调用系统安装器…'
        const native = await this.getNative()
        const task = await native.installAmr(amrPath)
        await this.waitTask(native, task.taskId, 300000)
        this.installed = true
        if (release.commit) await fs.writeFile(DATA_DIR + '/installed.json', JSON.stringify({ id: COMPONENT_ID, channel: this.updateChannel, commit: String(release.commit).toLowerCase(), tag: release.tag_name, installedAt: new Date().toISOString() }))
        await completeNotification(noticeId, COMPONENT_NAME + '组件安装完成')
        this.showStatus('组件安装完成')
      } catch (e) {
        this.error = '安装失败：' + (e && e.message ? e.message : e)
        if (noticeId) await completeNotification(noticeId, this.error, true)
      } finally {
        this.installingId = null
      }
    },
    async waitTask(native, taskId, timeoutMs) {
      const deadline = Date.now() + timeoutMs
      while (Date.now() < deadline) {
        const result = await native.taskStatus(taskId)
        if (!result.running) {
          if (Number(result.exitCode) !== 0) throw new Error(String(result.output || '系统安装器执行失败'))
          return result
        }
        await new Promise(resolve => setTimeout(resolve, 500))
      }
      throw new Error('系统安装任务超时')
    },
    showStatus(message) {
      this.status = message
    },
    formatDate(value) {
      if (!value) return '发布时间未知'
      return String(value).replace('T', ' ').replace('Z', ' UTC')
    },
    openSettings() { $falcon.navTo('component-settings') },
    openNotifications() { $falcon.navTo('notifications') },
    goBack() {
      this.$page.finish()
    }
  }
}
</script>

<style lang="less">
@import '../../styles/material.less';

.component-manager-page { width:100%; height:100%; background-color:@surface; flex-direction:column; }
.component-manager-header { height:48px; flex-direction:row; align-items:center; padding-left:16px; padding-right:16px; }
.component-back { width:48px; height:42px; justify-content:center; }
.component-back text { color:@on-surface; font-size:15px; }
.component-settings-icon { width:24px; height:24px; }\n.component-settings-panel { flex:1; padding:16px 18px; }
.component-channel-switch { margin:8px 0 16px; flex-direction:row; }
.component-channel-option { min-width:70px; height:32px; margin-right:8px; padding:0 12px; align-items:center; justify-content:center; border-radius:16px; background-color:@surface-container; }
.component-channel-option text { color:@on-surface-variant; font-size:12px; }
.component-channel-option-active { background-color:@primary-container; }
.component-channel-option-active text { color:@on-primary-container; font-weight:bold; }
.component-title { flex:1; color:@on-surface; font-size:19px; font-weight:bold; }
.component-notification { width:42px; height:40px; margin-left:8px; align-items:center; justify-content:center; }
.component-refresh { width:64px; height:40px; align-items:center; justify-content:center; background-color:@surface-container; border-radius:20px; }
.component-refresh text { color:@on-surface; font-size:13px; }
.component-toolbar { padding:10px 18px 12px; background-color:@surface-container-low; }
.component-channel { flex-direction:row; align-items:center; }
.component-channel-label { color:@on-surface; font-size:15px; font-weight:bold; }
.component-channel-hint { margin-left:12px; color:@on-surface-variant; font-size:11px; }
.component-source { margin-top:8px; flex-direction:row; align-items:center; }
.component-source-label { width:112px; color:@on-surface-variant; font-size:12px; }
.component-source-input { flex:1; height:36px; padding-left:10px; padding-right:10px; background-color:@surface; border-radius:8px; justify-content:center; }
.component-source-value { color:@on-surface; font-size:12px; }
.component-save { width:56px; height:34px; margin-left:8px; align-items:center; justify-content:center; border-radius:17px; background-color:@primary; }
.component-save text { color:@on-primary; font-size:12px; }
.component-list { flex:1; width:100%; padding:12px 16px; }
.component-card { margin-bottom:10px; padding:14px; border-radius:14px; background-color:@surface-container; }
.component-card-main { flex-direction:row; align-items:center; }
.component-card-copy { flex:1; }
.component-name { color:@on-surface; font-size:16px; font-weight:bold; }
.component-version { margin-top:4px; color:@primary; font-size:12px; }
.component-description { margin-top:4px; color:@on-surface-variant; font-size:12px; }
.component-date { margin-top:5px; color:@outline; font-size:10px; }
.component-actions { flex-direction:row; align-items:center; margin-left:12px; }\n.component-launch { width:58px; height:38px; margin-right:8px; border-radius:19px; background-color:@secondary-container; align-items:center; justify-content:center; }\n.component-launch-label { color:@on-secondary-container; font-size:12px; }\n.component-uninstall { min-width:56px; height:32px; padding:0 10px; align-items:center; justify-content:center; border-radius:8px; background-color:@error-container; }
.component-uninstall-label { color:@on-error-container; font-size:11px; font-weight:bold; }
.component-install { width:104px; height:38px; margin-left:12px; border-radius:19px; background-color:@primary; align-items:center; justify-content:center; }
.component-install-disabled { opacity:0.5; }
.component-install-label { color:@on-primary; font-size:12px; font-weight:bold; }
.component-empty { padding:24px; color:@on-surface-variant; font-size:13px; }
.component-error { padding:18px; color:@error; font-size:12px; }
.component-status { margin:6px 0; padding:10px 12px; border-radius:8px; background-color:@surface-container-high; }
.component-status-text { color:@on-surface; font-size:12px; }
.component-footer { padding:10px 4px 18px; }
.component-footer-text { color:@outline; font-size:10px; }
</style>
