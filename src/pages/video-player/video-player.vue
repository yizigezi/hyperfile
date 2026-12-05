<template>
  <PageFrame>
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
      <div class="rail-button rail-button-accent" @click="stopPlayback">
        <text class="video-rail-label">停止</text>
      </div>
    </template>
  </PageFrame>
</template>

<script>
import PageFrame from '../../components/PageFrame.vue'

// X5 的逻辑 UI 为 800×254，但 /dev/fb0 是 254×800 竖向坐标。
// 当前面板方向需要逆时针转置，避免画面上下倒置。
// 中间逻辑区域 (68,12,656,230) 映射到 framebuffer (12,76,230,656)。
const VIDEO_FB_RECT = { transpose: 2, x: 12, y: 76, width: 230, height: 656 }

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
      closing: false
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
        // open() 的 x/y/w/h 是 /dev/fb0 原始坐标，不是横屏 UI 坐标。
        // 逻辑中间区域 656×230 映射为物理 framebuffer 230×656，顺时针转置后写入。
        const rect = VIDEO_FB_RECT
        const result = this.player.open(
          this.filePath, 0, 0, 24, 1,
          rect.transpose, rect.x, rect.y, rect.width, rect.height
        )
        if (!result || result.ok !== true) {
          throw new Error(result && result.error ? result.error : '原生播放器启动失败')
        }
        this.started = true
        this.playing = true
        this.state = result.state || 'playing'
        this.durationMs = Number(result.durationMs) || 0
        this.pollTimer = setInterval(this.refreshStatus, 500)
        this.refreshStatus()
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
    stopPlayback() {
      if (!this.player) return
      try {
        this.player.stop()
      } catch (e) {
        this.error = e && e.message ? e.message : String(e)
      }
      this.started = false
      this.playing = false
      this.state = 'idle'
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
</style>
