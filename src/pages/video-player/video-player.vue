<template>
  <div class="video-page">
    <div class="video-controls">
      <div class="video-control-row">
        <div class="video-control-button" @click="goBack">
          <image class="video-control-icon" src="/assets/icons/arrow_back.png" />
        </div>
        <text class="video-heading">视频播放</text>
      </div>
      <text class="video-file-name">{{ fileName || '正在打开视频…' }}</text>
      <text class="video-status">{{ statusText }}</text>
      <div class="video-progress-track">
        <div class="video-progress-fill" :style="{width: progressPercent}"></div>
      </div>
      <text class="video-time">{{ timeText }}</text>
      <div class="video-action-row">
        <div class="video-action-button" @click="seekBy(-10000)">
          <text class="video-action-label">-10s</text>
        </div>
        <div class="video-action-button video-action-main" @click="togglePlayback">
          <text class="video-action-label">{{ playing ? '暂停' : '继续' }}</text>
        </div>
        <div class="video-action-button" @click="seekBy(10000)">
          <text class="video-action-label">+10s</text>
        </div>
      </div>
      <div class="video-bottom-row">
        <div class="video-stop-button" @click="stopPlayback">
          <text class="video-stop-label">停止播放</text>
        </div>
      </div>
      <text v-if="error" class="video-error">{{ error }}</text>
      <text class="video-hint">本地视频 · FFmpeg 软件解码</text>
    </div>
    <div class="video-output">
      <text v-if="!started && !error" class="video-output-message">正在初始化播放器…</text>
      <text v-else-if="error" class="video-output-message">播放器未能启动</text>
    </div>
  </div>
</template>

<script>
export default {
  name: 'video-player',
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
        // X5 逻辑屏幕 800×254；右侧 452×254 作为视频画面区域。
        // 本机视频默认 24fps，音频开启，transpose=1 与 X5 framebuffer 方向匹配。
        const result = this.player.open(this.filePath, 0, 0, 24, 1, 1, 348, 0, 452, 254)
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
.video-page {
  width: 800px;
  height: 254px;
  flex-direction: row;
  background-color: #101114;
}
.video-controls {
  width: 348px;
  height: 254px;
  padding: 12px 14px;
  flex-direction: column;
  background-color: #191b20;
}
.video-control-row {
  height: 34px;
  flex-direction: row;
  align-items: center;
}
.video-control-button {
  width: 34px;
  height: 30px;
  align-items: center;
  justify-content: center;
}
.video-control-icon { width: 22px; height: 22px; }
.video-heading { margin-left: 10px; color: #ffffff; font-size: 17px; font-weight: bold; }
.video-file-name {
  margin-top: 8px;
  color: #ffffff;
  font-size: 15px;
  max-height: 38px;
  overflow: hidden;
}
.video-status { margin-top: 4px; color: #aeb4c0; font-size: 12px; }
.video-progress-track {
  width: 100%;
  height: 5px;
  margin-top: 9px;
  background-color: #414650;
}
.video-progress-fill { height: 5px; background-color: #79a8ff; }
.video-time { margin-top: 4px; color: #c8cbd2; font-size: 11px; }
.video-action-row { margin-top: 10px; flex-direction: row; align-items: center; }
.video-action-button {
  width: 82px;
  height: 32px;
  margin-right: 7px;
  align-items: center;
  justify-content: center;
  background-color: #30343c;
}
.video-action-main { background-color: #315d9f; }
.video-action-label { color: #ffffff; font-size: 13px; font-weight: bold; }
.video-bottom-row { flex: 1; flex-direction: row; align-items: flex-end; }
.video-stop-button {
  width: 100px;
  height: 28px;
  align-items: center;
  justify-content: center;
  background-color: #442b30;
}
.video-stop-label { color: #ffb8bd; font-size: 12px; }
.video-error { margin-top: 5px; color: #ff858d; font-size: 11px; max-lines: 2; }
.video-hint { margin-top: 4px; color: #747b88; font-size: 10px; }
.video-output {
  width: 452px;
  height: 254px;
  align-items: center;
  justify-content: center;
  background-color: #000000;
}
.video-output-message { color: #9da3ad; font-size: 13px; }
</style>
