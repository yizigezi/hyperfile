<template>
  <div class="app-page">
    <div class="app-topbar">
      <div class="icon-btn" @click="goBack"><image class="material-icon" src="/assets/icons/arrow_back.png" /></div>
      <text class="app-title">通知</text>
      <div class="top-spacer"></div>
      <div class="icon-btn" @click="clearCompleted"><image class="material-icon" src="/assets/icons/close.png" /></div>
    </div>
    <scroller class="notification-list" scroll-y="true" show-scrollbar="false">
      <text v-if="items.length === 0" class="empty-text">暂无通知</text>
      <div class="notification-card" v-for="item in items" :key="item.id">
        <div class="notification-heading">
          <text class="notification-title">{{ item.title }}</text>
          <text class="notification-state">{{ stateText(item.status) }}</text>
        </div>
        <text class="notification-message">{{ item.message }}</text>
        <div class="notification-track" v-if="item.status === 'active' && item.progress >= 0">
          <div class="notification-fill" :style="{ width: Math.max(0, Math.min(100, item.progress)) + '%' }"></div>
        </div>
        <div class="notification-footer">
          <text class="notification-percent">{{ item.status === 'active' ? (item.progress >= 0 ? item.progress + '%' : '进行中') : (item.status === 'failed' ? '失败' : '完成') }}</text>
          <div class="notification-remove-hitbox" @click="remove(item.id)"><text class="notification-remove">移除通知</text></div>
        </div>
      </div>
    </scroller>
  </div>
</template>
<script>
import { getNotifications, removeNotification, clearCompletedNotifications } from '../../utils/Notifications.js'
export default {
  name: 'notifications',
  data() { return { items: [], timer: null } },
  created() { this.refresh() },
  methods: {
    async refresh() { this.items = await getNotifications() },
    onShow() { this.refresh(); if (!this.timer) this.timer = setInterval(this.refresh, 800) },
    onHide() { if (this.timer) clearInterval(this.timer); this.timer = null },
    onDestroy() { if (this.timer) clearInterval(this.timer); this.timer = null },
    async remove(id) { await removeNotification(id); this.refresh() },
    async clearCompleted() { await clearCompletedNotifications(); this.refresh() },
    stateText(status) { return status === 'active' ? '进行中' : (status === 'failed' ? '失败' : '已完成') },
    goBack() { this.$page.finish() }
  }
}
</script>
<style lang="less">
@import '../../styles/material.less';
.notification-list { flex:1; padding:14px 16px; }
.notification-card { margin-bottom:12px; padding:16px; border-radius:14px; background-color:@surface-container; }
.notification-heading,.notification-footer { flex-direction:row; align-items:center; }
.notification-title { flex:1; color:@on-surface; font-size:18px; font-weight:bold; line-height:25px; }
.notification-state,.notification-percent { color:@on-surface-variant; font-size:14px; }
.notification-message { margin-top:9px; color:@on-surface; font-size:16px; line-height:23px; }
.notification-track { height:8px; margin-top:12px; overflow:hidden; border-radius:4px; background-color:@surface-container-highest; }
.notification-fill { height:8px; border-radius:4px; background-color:@primary; }
.notification-footer { margin-top:10px; justify-content:space-between; align-items:center; }
.notification-remove-hitbox { min-width:84px; min-height:40px; padding:0 12px; justify-content:center; align-items:center; border-radius:9px; background-color:@surface-container-highest; }
.notification-remove { color:@primary; font-size:15px; font-weight:bold; }
</style>
