<template>
  <div class="reader-page page-frame">
    <div class="page-frame-back">
      <slot name="back"></slot>
    </div>
    <div class="page-frame-left">
      <scroller class="page-frame-left-scroll" scroll-y="true" show-scrollbar="false">
        <div class="page-frame-left-content">
          <slot name="left"></slot>
        </div>
      </scroller>
    </div>
    <div class="page-frame-center">
      <slot name="center"></slot>
    </div>
    <div class="page-frame-right">
      <scroller class="page-frame-right-scroll" scroll-y="true" show-scrollbar="false">
        <div class="page-frame-right-content">
          <slot name="right"></slot>
        </div>
      </scroller>
    </div>
    <div class="page-frame-dialog-host" v-if="dialogVisible">
      <slot name="dialog"></slot>
    </div>
  </div>
</template>

<script>
export default {
  name: 'PageFrame',
  props: {
    dialogTarget: {
      type: String,
      default: 'default'
    }
  },
  data() {
    return {
      dialogVisible: false
    }
  },
  created() {
    this.onPageFrameDialog = (event) => {
      const data = event && event.data ? event.data : {}
      if (data.target !== this.dialogTarget) return
      this.dialogVisible = !!data.visible
    }
    $falcon.on('hyperfile:page-frame-dialog', this.onPageFrameDialog)
  },
  beforeDestroy() {
    $falcon.off('hyperfile:page-frame-dialog', this.onPageFrameDialog)
  }
}
</script>

<style lang="less">
.page-frame {
  width: 100%;
  height: 100%;
  position: relative;
  flex-direction: row;
}

/* Shared modal layer for every page using PageFrame.
   Dialog masks render above the rails and center content. */
.page-frame-dialog-host {
  position: absolute;
  left: 0;
  right: 0;
  top: 0;
  bottom: 0;
  z-index: 40;
}

.page-frame-back {
  position: absolute;
  left: 0;
  top: 8px;
  width: 68px;
  height: 52px;
  align-items: center;
  justify-content: flex-start;
  z-index: 20;
}

/* 左侧顶部 64px 为返回按钮安全区，插槽内容只占用其下方空间。 */
.page-frame-left {
  width: 68px;
  height: 100%;
  flex-shrink: 0;
  flex-direction: column;
  padding-top: 64px;
}

.page-frame-left-scroll {
  width: 68px;
  height: 0;
  flex: 1;
}

.page-frame-left-content {
  width: 68px;
  min-height: 100%;
  flex-direction: column;
  align-items: center;
  justify-content: center;
}

.page-frame-center {
  width: 0;
  min-width: 0;
  height: 100%;
  flex: 1;
  flex-direction: column;
}

.page-frame-right {
  width: 76px;
  height: 100%;
  flex-shrink: 0;
  flex-direction: column;
}

.page-frame-right-scroll {
  width: 76px;
  height: 0;
  flex: 1;
}

.page-frame-right-content {
  width: 76px;
  min-height: 100%;
  flex-direction: column;
  align-items: center;
  justify-content: center;
}
</style>
