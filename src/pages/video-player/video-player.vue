<template>
  <PageFrame dialog-target="video-player">
    <template slot="back">
      <div class="rail-button back-button" @click="goBack">
        <image class="material-icon" src="/assets/icons/arrow_back.png" />
      </div>
    </template>
    <template slot="left">
      <div class="rail-button rail-button-accent" @click="togglePlayback">
        <text class="video-rail-label">{{ playing ? '暂停' : '播放' }}</text>
      </div>
      <text class="rail-progress">{{ fileName || '视频' }}</text>
      <text class="rail-progress">{{ timeText }}</text>
    </template>

    <template slot="center">
    <div class="center-content video-center">
      <text v-if="!started && !error" class="video-message">正在初始化播放器…</text>
      <text v-else-if="error" class="video-message">{{ error }}</text>
    </div>
    </template>

    <template slot="right">
      <div class="rail-button" @click="seekBy(-10000)">
        <text class="video-rail-label">-10s</text>
      </div>
      <div class="rail-button" @click="seekBy(10000)">
        <text class="video-rail-label">+10s</text>
      </div>
      <div class="video-settings-button" @click="toggleSettings">
        <text class="video-rail-label">设置</text>
      </div>
    </template>

    <template slot="dialog">
      <div class="reader-panel-mask page-frame-dialog-mask" v-if="settingsVisible" @click="closeSettings">
        <div class="reader-panel" @click.stop>
          <div class="reader-panel-header" :style="{flexDirection: 'row'}">
            <text class="reader-panel-title">播放设置</text>
            <div class="reader-panel-close" @click="closeSettings">
              <image class="material-icon" src="/assets/icons/close.png" />
            </div>
          </div>
          <text class="reader-setting-label">画面比例</text>
          <div class="segment video-aspect-options">
            <div :class="aspectMode === 'stretch' ? 'segment-item-active' : 'segment-item'" @click="changeAspectMode('stretch')">
              <text :class="aspectMode === 'stretch' ? 'segment-text-active' : 'segment-text'">拉伸填满</text>
            </div>
            <div :class="aspectMode === 'contain' ? 'segment-item-active' : 'segment-item'" @click="changeAspectMode('contain')">
              <text :class="aspectMode === 'contain' ? 'segment-text-active' : 'segment-text'">保持原比例</text>
            </div>
          </div>
          <text class="dialog-description">保持原比例时，画面可能出现黑边；拉伸填满会铺满播放区域。</text>
        </div>
      </div>
    </template>
  </PageFrame>
</template>

<script>
import PageFrame from '../../components/PageFrame.vue'

// X5 的逻辑 UI 为 800×254，但 /dev/fb0 是 254×800 竖向坐标。
// 中间逻辑区域 (68,12,656,230) 映射到 framebuffer (12,76,230,656)。
// 使用顺时针转置把横向 UI 画面映射到物理 framebuffer。
const VIDEO_FB_RECT = { transpose: 1, x: 12, y: 76, width: 230, height: 656 }

export default {
  name: 'video-player',
  components: { PageFrame },
  data() {
    return {
      filePath: '',
      fileName: '',
      player: null,
      started: false,
      playing: false,
      positionMs: 0,
      durationMs: 0,
      state: 'idle',
      error: '',
      pollTimer: null,
      closing: false,
      aspectMode: 'contain',
      settingsVisible: false
    }
  },
  computed: {
    progressPercent() {
      if (this.durationMs <= 0) return '0%'
      return Math.max(0, Math.min(100, this.positionMs / this.durationMs * 100)) + '%'
    },
    timeText() {
      return this.formatTime(this.positionMs) + ' / '
        + (this.durationMs > 0 ? this.formatTime(this.durationMs) : '--:--')
    },
    statusText() {
      if (this.error) return '播放失败'
      if (!this.started) return '初始化中'
      if (this.state === 'paused') return '已暂停'
      if (this.state === 'ended') return '播放结束'
      if (this.state === 'error') return '播放出错'
      return '正在播放'
    }
  },
  methods: {
    onLoad(options) {
      this.startPlayback(options)
    },
    onShow() {
      if (!this.filePath) this.startPlayback()
    },
    onUnload() {
      this.closing = true
      if (this.pollTimer) {
        clearInterval(this.pollTimer)
        this.pollTimer = null
      }
      this.releasePlayer()
    },
    async startPlayback(options) {
      if (this.started || this.player) return
      const target = options || (this.$page && this.$page.options) || {}
      if (!target.path) {
        this.error = '没有收到视频文件路径'
        return
      }
      this.filePath = String(target.path)
      this.fileName = String(target.name || target.path)
      try {
        const module = await import('player')
        if (this.closing) return
        this.player = module.default || module
        if (!this.player || typeof this.player.open !== 'function') {
          throw new Error('原生播放器模块未提供 open()')
        }
        this.openPlayer(0)
      } catch (e) {
        this.error = e && e.message ? e.message : String(e)
        this.state = 'error'
      }
    },
    openPlayer(startMs) {
      // 15th native argument selects stretch (1) or preserve-aspect (0).
      const rect = VIDEO_FB_RECT
      const result = this.player.open(
        this.filePath, startMs || 0, this.durationMs || 0, 24, 1,
        rect.transpose, rect.x, rect.y, rect.width, rect.height,
        null, null, null, null, this.aspectMode === 'stretch' ? 1 : 0
      )
      if (!result || result.ok !== true) {
        throw new Error(result && result.error ? result.error : '原生播放器启动失败')
      }
      this.started = true
      this.playing = true
      this.state = result.state || 'playing'
      this.positionMs = Number(result.positionMs) || startMs || 0
      this.durationMs = Number(result.durationMs) || this.durationMs || 0
      if (this.pollTimer) clearInterval(this.pollTimer)
      this.pollTimer = setInterval(this.refreshStatus, 500)
      this.refreshStatus()
    },
    toggleSettings() {
      if (this.settingsVisible) {
        this.closeSettings()
        return
      }
      this.settingsVisible = true
      $falcon.trigger('hyperfile:page-frame-dialog', {
        target: 'video-player',
        visible: true
      })
    },
    closeSettings() {
      this.settingsVisible = false
      $falcon.trigger('hyperfile:page-frame-dialog', {
        target: 'video-player',
        visible: false
      })
    },
    changeAspectMode(mode) {
      if (mode !== 'stretch' && mode !== 'contain') return
      if (this.aspectMode === mode) {
        this.closeSettings()
        return
      }
      this.aspectMode = mode
      this.closeSettings()
      if (!this.player || !this.started) return
      const resumePlayback = this.playing
      const position = this.positionMs
      try {
        this.player.stop()
        this.started = false
        this.openPlayer(position)
        if (!resumePlayback) {
          this.player.pause()
          this.playing = false
          this.state = 'paused'
        }
      } catch (e) {
        this.error = e && e.message ? e.message : String(e)
        this.state = 'error'
      }
    },
    refreshStatus() {
      if (!this.player || this.closing) return
      try {
        const status = this.player.status()
        if (!status) return
        this.state = status.state || this.state
        this.playing = this.state === 'playing'
        this.positionMs = Math.max(0, Number(status.positionMs) || this.positionMs)
        this.durationMs = Math.max(0, Number(status.durationMs) || this.durationMs)
        if (this.state === 'error' && status.error) this.error = status.error
      } catch (e) {
        this.error = e && e.message ? e.message : String(e)
        this.state = 'error'
      }
    },
    togglePlayback() {
      if (!this.player || !this.started) return
      try {
        const result = this.playing ? this.player.pause() : this.player.resume()
        if (result && result.ok === false) throw new Error(result.error || '播放控制失败')
        this.playing = !this.playing
        this.state = this.playing ? 'playing' : 'paused'
      } catch (e) {
        this.error = e && e.message ? e.message : String(e)
      }
    },
    seekBy(delta) {
      if (!this.player || !this.started) return
      try {
        const target = Math.max(0, this.positionMs + delta)
        const result = this.player.seek(target)
        if (result && result.ok === false) throw new Error(result.error || '定位失败')
        this.positionMs = Number(result.positionMs) || target
        this.state = result.state || this.state
        this.playing = this.state === 'playing'
        this.error = ''
      } catch (e) {
        this.error = e && e.message ? e.message : String(e)
      }
    },
    releasePlayer() {
      if (!this.player) return
      try {
        this.player.release()
      } catch (e) {
        // 页面卸载时只做尽力清理，不再更新已销毁页面状态。
      }
      this.player = null
    },
    goBack() {
      this.releasePlayer()
      this.$page.finish()
    },
    formatTime(value) {
      const total = Math.floor(Math.max(0, Number(value) || 0) / 1000)
      const hours = Math.floor(total / 3600)
      const minutes = Math.floor((total % 3600) / 60)
      const seconds = total % 60
      const mm = (hours > 0 ? String(minutes).padStart(2, '0') : String(minutes))
      const ss = String(seconds).padStart(2, '0')
      return (hours > 0 ? hours + ':' : '') + mm + ':' + ss
    }
  }
}
</script>

<style lang="less">
@import '../../styles/material.less';

.video-center {
  align-items: center;
  justify-content: center;
  background-color: #000000;
}

.video-message {
  color: #ffffff;
  font-size: 13px;
  max-width: 580px;
  max-height: 48px;
  text-align: center;
}

.video-rail-label {
  color: @on-surface;
  font-size: 13px;
  font-weight: bold;
  text-align: center;
}

.video-settings-button {
  width: 52px;
  height: 40px;
  margin-top: 2px;
  margin-bottom: 2px;
  border-radius: 18px;
  align-items: center;
  justify-content: center;
  background-color: @surface-container-high;
}

.video-settings-card {
  width: 420px;
}

.video-setting-label {
  color: @on-surface;
  font-size: 16px;
  font-weight: bold;
  margin-top: 8px;
}

.video-aspect-options {
  width: 100%;
  margin-top: 10px;
  margin-bottom: 10px;
  justify-content: space-around;
}
</style>
